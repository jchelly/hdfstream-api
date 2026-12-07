#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include <hdf5.h>

#include "dataset_cache.h"
#include "chunk_cache_params.h"

#define MAX_OPEN_VDS_FILES 4

/* Comparison function for dataset names */
static int cmpfunc(const void *val1, const void *val2) {
  return strcmp(val1, val2);
}

/* Allocate a new dataset cache entry */
static struct dataset_cache_entry *dataset_cache_entry_new(hid_t dataset_id, const char *name) {

  struct dataset_cache_entry *entry = malloc(sizeof(struct dataset_cache_entry));

  /* Store the dataset ID etc */
  dataset_cache_entry_init(entry, dataset_id);

  /* Store the dataset name */
  assert(entry->name == NULL);
  size_t len = strlen(name);
  entry->name = malloc((len+1)*sizeof(char));
  strcpy(entry->name, name);

  return entry;
}

/* Initialize a cache entry */
void dataset_cache_entry_init(struct dataset_cache_entry *dce, hid_t dataset_id) {

  /* Store the dataset handle */
  dce->dataset_id = dataset_id;

  /* Set some default values */
  dce->name = NULL;
  dce->file_is_open = NULL;
  dce->nr_files_open = 0;
  dce->nr_files = 0;

#ifndef SHADOW_CACHE

  /* Try to determine if this is a virtual dataset */
  hid_t create_plist = H5Dget_create_plist(dce->dataset_id);
  if(create_plist >= 0) {
    if(H5Pget_layout(create_plist) == H5D_VIRTUAL) {
      herr_t err = H5Pget_virtual_count(create_plist, &(dce->nr_files));
      if(err < 0)dce->nr_files = 0;
    }
    H5Pclose(create_plist);
  }

  /* If this is a virtual dataset, allocate the array of open file flags */
  if(dce->nr_files > 0) {
    dce->file_is_open = malloc(dce->nr_files*sizeof(bool));
    if(dce->file_is_open) {
      for(size_t i=0; i<dce->nr_files; i+=1) {
        dce->file_is_open[i] = false;
      }
    } else {
      dce->nr_files = 0;
    }
  }
#endif
}

/* Clean up memory in a cache entry (e.g. for use with a static cache entry) */
void dataset_cache_entry_cleanup(struct dataset_cache_entry *entry) {
  if(entry->name) {
    free(entry->name);
    entry->name = NULL;
  }
  if(entry->file_is_open) {
    free(entry->file_is_open);
    entry->file_is_open = NULL;
  }
}

/* Deallocate a cache entry */
static void dataset_cache_entry_free(struct dataset_cache_entry *entry) {
  dataset_cache_entry_cleanup(entry);
  free(entry);
}

/* Create a new, empty cache for a file */
struct dataset_cache *dataset_cache_new(hid_t file_id, const int max_open_datasets) {

  struct dataset_cache *cache = malloc(sizeof(struct dataset_cache));
  cache->map = ordered_map_new(cmpfunc);
  cache->file_id = file_id;
  cache->max_open_datasets = max_open_datasets;
  return cache;
}

/* Deallocate a dataset cache */
void dataset_cache_free(struct dataset_cache *ds_cache) {

  /* Close all datasets and free cache entries */
  while(ordered_map_size(ds_cache->map) > 0) {
    struct dataset_cache_entry *last_entry = ordered_map_remove_tail(ds_cache->map);
#ifndef SHADOW_CACHE
    H5Dclose(last_entry->dataset_id);
#endif
    dataset_cache_entry_free(last_entry);
  }
  ordered_map_free(ds_cache->map);
  free(ds_cache);
}

/* Open a new dataset */
struct dataset_cache_entry *dataset_cache_open_dataset(struct dataset_cache *ds_cache, const char *name) {

  /* Check if this dataset is already open */
  struct dataset_cache_entry *entry = ordered_map_lookup(ds_cache->map, name);
  if(entry) {
    /* Dataset is cached. Move to start of list and return a pointer to the entry */
    assert(strcmp(entry->name, name)==0);
    ordered_map_make_item_head(ds_cache->map, name);
    return entry;
  }

  /* Not cached. Try to open the dataset */
#ifndef SHADOW_CACHE
  hid_t dapl_id = H5Pcreate(H5P_DATASET_ACCESS);
  H5Pset_chunk_cache(dapl_id, CHUNK_CACHE_RDCC_NSLOTS , CHUNK_CACHE_RDCC_NBYTES , CHUNK_CACHE_RDCC_W0 );
  hid_t dataset_id = H5Dopen(ds_cache->file_id, name, dapl_id);
  H5Pclose(dapl_id);
  if(dataset_id < 0)return NULL; /* Failed to open the dataset */
#else
  hid_t dataset_id = 0; /* Dummy dataset ID for the cache entry */
#endif

  /* If we already have the max number of entries, will need to close last dataset in list */
  assert(ds_cache->max_open_datasets>=1);
  while(ordered_map_size(ds_cache->map) >= ds_cache->max_open_datasets) {
    struct dataset_cache_entry *last_entry = ordered_map_remove_tail(ds_cache->map);
#ifndef SHADOW_CACHE
    H5Dclose(last_entry->dataset_id);
#endif
    dataset_cache_entry_free(last_entry);
  }

  /* Dataset open worked, so create a new cache entry at the head of the list */
  struct dataset_cache_entry *new_entry = dataset_cache_entry_new(dataset_id, name);
  ordered_map_add_item_head(ds_cache->map, new_entry->name, new_entry);

  return new_entry;
}

void dataset_cache_entry_update_open_files(struct dataset_cache_entry *dce, hsize_t length,
                                           hsize_t start, hsize_t count) {

  /* If this is not a virtual dataset, the array of flags is not allocated
     and the number of files is zero  */
  if(dce->nr_files == 0) {
    assert(dce->file_is_open == NULL);
    return;
  } else {
    assert(dce->file_is_open != NULL);
  }

  /* Determine how many files we expect the elements to be spread over */
  size_t nr_files = dce->nr_files;
  if(nr_files > length)nr_files = length;

  /* If we only have a small number of files or elements, there's nothing to do */
  if(nr_files <= MAX_OPEN_VDS_FILES)return;
  if(length <= MAX_OPEN_VDS_FILES)return;
  if(nr_files < 2)return;

  /* Assume equal partitioning between files */
  assert(nr_files > 0);
  double elements_per_file = ((double) length) / ((double) nr_files);
  assert(elements_per_file > 0);

  /* Find range of affected files */
  hsize_t file_start = floor(((double) start) / elements_per_file);
  if(file_start >= nr_files)file_start = nr_files-1;
  hsize_t file_end = floor(((double) (start+count)) / elements_per_file);
  if(file_end >= nr_files)file_end = nr_files-1;

  /* Update the file open flags */
  if(dce->file_is_open) {
    for(hsize_t file_nr=file_start; file_nr<=file_end; file_nr+=1) {
      assert(file_nr < dce->nr_files);
      if(!dce->file_is_open[file_nr]) {
        dce->file_is_open[file_nr] = true;
        dce->nr_files_open += 1;
      }
    }
  }
}

int dataset_cache_entry_refresh_needed(struct dataset_cache_entry *dce) {

  /* Check if we have too many open files (always zero for non-virtual datasets) */
  if(dce->nr_files_open <= MAX_OPEN_VDS_FILES) {
    return 0;
  } else {
    return 1;
  }
}


void dataset_cache_entry_refresh(struct dataset_cache_entry *dce) {

#ifndef SHADOW_CACHE
  /* Close any open files */
  H5Drefresh(dce->dataset_id);
#endif

  /* Flag all files as closed */
  assert(dce->file_is_open);
  if(dce->file_is_open) {
    for(size_t i=0; i<dce->nr_files; i+=1) {
      dce->file_is_open[i] = false;
    }
  }
  dce->nr_files_open = 0;
}
