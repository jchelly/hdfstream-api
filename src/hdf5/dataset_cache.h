#ifndef __DATASET_CACHE_H
#define __DATASET_CACHE_H

#include <stdlib.h>
#include <hdf5.h>
#include <stdbool.h>

#include "ordered_map.h"

/* Dataset cache info for one open file */
struct dataset_cache {
  int max_open_datasets;
  hid_t file_id;             /* Associated HDF5 file ID */
  struct ordered_map *map; /* Ordered map of dataset_cache_entry structs */
};

/* Information we store about each dataset */
struct dataset_cache_entry {
  hid_t dataset_id;
  char *name;
  size_t nr_files_open; /* proxy for the number of open files in a virtual dataset */
  size_t nr_files;      /* how many virtual dataset mappings (assumed to be files) we have */
  bool *file_is_open;   /* flags which files are open */
};

/* Create a new, empty cache for a file */
struct dataset_cache *dataset_cache_new(hid_t file_id, const int max_open_datasets);

/* Open a new dataset */
struct dataset_cache_entry *dataset_cache_open_dataset(struct dataset_cache *ds_cache, const char *name);

/* Deallocate a cache */
void dataset_cache_free(struct dataset_cache *ds_cache);

/* Initialize a static cache entry struct */
void dataset_cache_entry_init(struct dataset_cache_entry *dce, hid_t dataset_id);

/* Finalize a static cache entry struct. Does not close the dataset. */
void dataset_cache_entry_cleanup(struct dataset_cache_entry *dce);

/* Update approximate count of currently open VDS sub-files */
void dataset_cache_entry_update_open_files(struct dataset_cache_entry *dce, hsize_t length,
                                           hsize_t start, hsize_t count);

/* Close all VDS sub-files */
void dataset_cache_entry_refresh(struct dataset_cache_entry *dce);

/* Check if we have too many VDS sub files open */
int dataset_cache_entry_refresh_needed(struct dataset_cache_entry *dce);

#endif
