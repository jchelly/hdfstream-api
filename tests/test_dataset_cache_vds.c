#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <hdf5.h>

#include "verify.h"
#include "verify_all_closed.h"
#include "file_cache.h"
#include "create_test_file.h"


static hid_t open_dataset(struct file_cache_entry *file, char *datasetname) {
  struct dataset_cache_entry *dce = file_cache_open_dataset(file, datasetname);

  /* In this case, we're opening virtual datasets */
  verify(dce->nr_files > 0);
  verify(dce->file_is_open != NULL);

  return dce->dataset_id;
}


static hid_t create_1d_dataset(hid_t file_id, char *name, hsize_t length, int value) {

  hsize_t dims[1];
  dims[0] = length;
  hid_t dspace_id = H5Screate_simple(1, dims, NULL);
  hid_t dataset_id = H5Dcreate(file_id, name, H5T_NATIVE_INT, dspace_id, H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT);
  int *data = malloc(sizeof(int)*dims[0]);
  for(hsize_t i=0; i<dims[0]; i+=1) {
    data[i] = value;
  }
  H5Dwrite(dataset_id, H5T_NATIVE_INT, H5S_ALL, H5S_ALL, H5P_DEFAULT, data);
  free(data);
  H5Sclose(dspace_id);
  return dataset_id;
}


int main(int argc, char *argv[]) {

  (void) argc;
  (void) argv;

#define LENGTH 100
  int data[LENGTH];

  /* Create a new file cache */
#define MAX_OPEN_FILES 10
#define MAX_OPEN_DATASETS 10
  struct file_cache *fc = file_cache_new(MAX_OPEN_FILES, MAX_OPEN_DATASETS);

  /* Create a HDF5 file with multiple 1D datasets */
  const int nr_datasets = MAX_OPEN_DATASETS+1;
  const char filename[] = "./tmp/vds_dataset_test.hdf5";
  char datasetname[500];
  hid_t file_id = H5Fcreate(filename, H5F_ACC_TRUNC, H5P_DEFAULT, H5P_DEFAULT);
  verify(file_id>=0);
  for(int i=0; i<nr_datasets; i+=1) {

    /* Create a dataset */
    snprintf(datasetname, 500, "SourceDataset_%04d", i);
    hid_t dataset_id = create_1d_dataset(file_id, datasetname, LENGTH , i);
    verify(dataset_id>=0);
    H5Dclose(dataset_id);

    /* Create a virtual dataset that refers to the new dataset */
    char vdsname[500];
    snprintf(vdsname, 500, "Dataset_%04d", i);
    create_virtual_dataset(file_id, datasetname, vdsname, /* nr_mappings = */ 10);

  }
  H5Fclose(file_id);

  /* Open the file */
  struct file_cache_entry *file = file_cache_open_file(fc, filename);
  verify(file);

  /* Fully populate the dataset cache */
  hid_t dataset_ids[nr_datasets];
  for(int i=0; i<MAX_OPEN_DATASETS; i+=1) {
    snprintf(datasetname, 500, "Dataset_%04d", i);
    dataset_ids[i] = open_dataset(file, datasetname);
    verify(dataset_ids[i]>=0);
    /* Check we opened the right dataset by reading its value */
    H5Dread(dataset_ids[i], H5T_NATIVE_INT, H5S_ALL, H5S_ALL, H5P_DEFAULT, data);
    verify(i==data[0]);
  }

  /* Opening any of these datasets should return the same dataset handle again */
  for(int i=0; i<MAX_OPEN_DATASETS; i+=1) {
    snprintf(datasetname, 500, "Dataset_%04d", i);
    hid_t dataset_id = open_dataset(file, datasetname);
    verify(dataset_id == dataset_ids[i]);
    /* Check we opened the right dataset by reading its value */
    H5Dread(dataset_id, H5T_NATIVE_INT, H5S_ALL, H5S_ALL, H5P_DEFAULT, data);
    verify(i==data[0]);
  }

  /* Open one more dataset so that dataset 0 should get evicted from the cache */
  snprintf(datasetname, 500, "Dataset_%04d", MAX_OPEN_DATASETS);
  hid_t dataset_id = open_dataset(file, datasetname);
  verify(dataset_id>=0);

  /* Reopen dataset 0 and verify that we get a new dataset handle */
  snprintf(datasetname, 500, "Dataset_%04d", 0);
  dataset_id = open_dataset(file, datasetname);
  verify(dataset_id != dataset_ids[0]);

  /* Now try opening datasets at random and making sure we get the right one */
  srand(0);
  const int nr_rep = 1000;
  for(int rep=0; rep<nr_rep; rep+=1) {
    int i = rand() % nr_datasets;
    snprintf(datasetname, 500, "Dataset_%04d", i);
    dataset_id = open_dataset(file, datasetname);
    verify(dataset_id>=0);
    /* Check we opened the right dataset by reading its value */
    H5Dread(dataset_id, H5T_NATIVE_INT, H5S_ALL, H5S_ALL, H5P_DEFAULT, data);
    verify(i==data[0]);
  }

  file_cache_free(fc);
  verify_all_closed();
  return 0;
}
