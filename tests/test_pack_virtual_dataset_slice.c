#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <msgpack.h>
#include <msgpack/fbuffer.h>
#include <hdf5.h>

#include "verify.h"
#include "verify_all_closed.h"
#include "pack_dataset.h"
#include "create_test_file.h"
#include "pack_multiple_slices_1d.h"


static void run_test(size_t nr_mappings, hsize_t length) {

  /* Create a file for testing */
  hid_t file_id = create_file_in_memory();
  verify(file_id>=0);

  /* Create a the data array */
  const int nr_elements = length;
  int *dsdata = malloc(sizeof(int)*nr_elements);
  for(int i=0; i<nr_elements; i+=1)
    dsdata[i] = i;

  /* Create a dataset and write the array to it */
  hsize_t dims[1] = {(hsize_t) nr_elements};
  hid_t dspace_id = H5Screate_simple(1, dims, NULL);
  hid_t dataset_id = H5Dcreate(file_id, "int_data_1d", H5T_NATIVE_INT,
                               dspace_id, H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT);
  H5Dwrite(dataset_id, H5T_NATIVE_INT, H5S_ALL, H5S_ALL, H5P_DEFAULT, dsdata);
  free(dsdata);
  H5Sclose(dspace_id);

  /* Create a virtual dataset mapped to the real dataset */
  create_virtual_dataset_simple(file_id, "int_data_1d", "int_data_1d_vds", nr_mappings);
  hid_t vds_id = H5Dopen(file_id, "int_data_1d_vds", H5P_DEFAULT);

  /* Check we have the expected VDS mappings */
  hid_t plist_id = H5Dget_create_plist(vds_id);
  size_t mapping_count;
  verify(H5Pget_virtual_count(plist_id, &mapping_count) >= 0);
  H5Pclose(plist_id);
  verify(mapping_count == nr_mappings);

  hsize_t start[1];
  hsize_t count[1];
  size_t buffer_size = 1024;
  size_t max_size = 10*1024;
  bool succeeds = true;

  /* Try packing the full dataset */
  start[0] = 0;
  count[0] = length;
  pack_multiple_slices_1d(vds_id, 1, 1, start, count, succeeds, buffer_size, max_size);

  /* Try an out of range slice */
  start[0] = 0;
  count[0] = length+1;
  pack_multiple_slices_1d(vds_id, 1, 1, start, count, false, buffer_size, max_size);

  /* Try another out of range slice */
  start[0] = length;
  count[0] = 1;
  pack_multiple_slices_1d(vds_id, 1, 1, start, count, false, buffer_size, max_size);

  /* And another */
  start[0] = 10*length;
  count[0] = 100;
  pack_multiple_slices_1d(vds_id, 1, 1, start, count, false, buffer_size, max_size);

  /* Try some one element slices */
  for(hsize_t i=0; i<length; i+=1) {
    start[0] = i;
    count[0] = 1;
    pack_multiple_slices_1d(vds_id, 1, 1, start, count, succeeds, buffer_size, max_size);
  }

  /* Try some random slices */
  if(length > 0) {
    unsigned int seed = 0;
    int nr_slices = 100;
    for(int slice_nr=0; slice_nr<nr_slices; slice_nr+=1) {
      start[0] = rand_r(&seed) % length;
      count[0] = rand_r(&seed) % length;
      succeeds = start[0] + count[0] <= length;
      pack_multiple_slices_1d(vds_id, 1, 1, start, count, succeeds, buffer_size, max_size);
    }
  }

  /* Tidy up HDF5 data */
  H5Dclose(vds_id);
  H5Dclose(dataset_id);
  H5Fclose(file_id);
  verify_all_closed();
}


int main(int argc, char *argv[]) {

  (void) argc;
  (void) argv;

  printf("msgpack-c version is %s\n", MSGPACK_VERSION);

  /* Repeat test with different numbers of VDS mappings */
  int nr_mapping_tests = 7;
  size_t all_nr_mappings[] = {1, 2, 3, 4, 5, 10, 23};
  for(int mapping_test_nr=0; mapping_test_nr<nr_mapping_tests; mapping_test_nr+=1) {
    size_t nr_mappings = all_nr_mappings[mapping_test_nr];

    /* Repeat test with different dataset lengths */
    int nr_length_tests = 11;
    hsize_t all_lengths[] = {0, 1, 2, 3, 4, 5, 10, 17, 30, 500, 1000};
    for(int length_test_nr=0; length_test_nr<nr_length_tests; length_test_nr+=1) {
      hsize_t length = all_lengths[length_test_nr];

      printf("Test case with nr_mappings = %d and length = %d\n", (int) nr_mappings, (int) length);
      run_test(nr_mappings, length);
    }
  }

  return 0;
}
