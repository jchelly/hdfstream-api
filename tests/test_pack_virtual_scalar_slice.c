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
#include "decode_ndarray.h"


static void run_test(size_t nr_mappings) {

  /* Create a file for testing */
  hid_t file_id = create_file_in_memory();
  verify(file_id>=0);

  /* Create the data array */
  const int nr_elements = 1;
  int *dsdata = malloc(sizeof(int)*nr_elements);
  for(int i=0; i<nr_elements; i+=1)
    dsdata[i] = i;

  /* Create a dataset and write the scalar to it */
  int data = 957;
  hid_t dspace_id = H5Screate(H5S_SCALAR);
  hid_t dataset_id = H5Dcreate(file_id, "int_data_scalar", H5T_NATIVE_INT,
                               dspace_id, H5P_DEFAULT, H5P_DEFAULT, H5P_DEFAULT);
  H5Dwrite(dataset_id, H5T_NATIVE_INT, H5S_ALL, H5S_ALL, H5P_DEFAULT, &data);
  free(dsdata);
  H5Sclose(dspace_id);

  /* Create a virtual dataset mapped to the real dataset */
  create_virtual_dataset_simple(file_id, "int_data_scalar", "int_data_scalar_vds", nr_mappings);
  hid_t vds_id = H5Dopen(file_id, "int_data_scalar_vds", H5P_DEFAULT);

  /* Check we have the expected VDS mappings */
  hid_t plist_id = H5Dget_create_plist(vds_id);
  size_t mapping_count;
  verify(H5Pget_virtual_count(plist_id, &mapping_count) >= 0);
  H5Pclose(plist_id);
  verify(mapping_count == nr_mappings);

  /* Set up a msgpack packer to pack to a memory buffer */
  msgpack_sbuffer *buffer = msgpack_sbuffer_new();
  msgpack_packer *pk = msgpack_packer_new(buffer, msgpack_sbuffer_write);

  /* Pack a slice of the dataset to the buffer */
  struct dataset_cache_entry dce;
  dataset_cache_entry_init(&dce, dataset_id);
  int rank = 0;
  int nr_slices = 1;
  size_t buffer_size = 1024;
  verify(pack_dataset_multi_slice(&dce, rank, nr_slices, NULL, NULL, buffer_size, *pk) == 0);
  dataset_cache_entry_cleanup(&dce);

  /* Now unpack the data */
  msgpack_unpacked msg;
  msgpack_unpacked_init(&msg);
  verify(msgpack_unpack_next(&msg, buffer->data, buffer->size, NULL) == MSGPACK_UNPACK_SUCCESS);

  /* Interpret the unpacked data as an ndarray */
  struct ndarray arr = decode_ndarray(msg.data);
  verify(arr.status==0);

  /* Check scalar value */
  verify(arr.rank==0);
  int *arr_data = (int *) arr.data;
  verify(arr_data[0] == data);

  /* Tidy up msgpack unpacker */
  msgpack_unpacked_destroy(&msg);
  free(arr.data);

  /* Tidy up msgpack packer data */
  msgpack_sbuffer_free(buffer);
  msgpack_packer_free(pk);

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
    printf("Test case with nr_mappings = %d\n", (int) nr_mappings);
    run_test(nr_mappings);
  }

  return 0;
}
