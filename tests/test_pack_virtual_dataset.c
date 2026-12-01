#include <stdio.h>
#include <stdint.h>
#include <msgpack.h>
#include <msgpack/fbuffer.h>
#include <hdf5.h>

#include "verify.h"
#include "verify_all_closed.h"
#include "pack_dataset.h"
#include "create_test_file.h"
#include "decoder.h"
#include "pack_and_decode.h"


static void run_test(size_t nr_mappings) {

  /* Create a file for testing */
  hid_t file_id = create_file_in_memory();
  verify(file_id>=0);

  /* Create a 1D int array */
  const int nr_elements = 10000;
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
  create_virtual_dataset(file_id, "int_data_1d", "int_data_1d_vds", nr_mappings);
  hid_t vds_id = H5Dopen(file_id, "int_data_1d_vds", H5P_DEFAULT);

  /* Pack the object and decode the result */
  size_t buffer_size = 1024; /* Unrealistically small so we write multiple chunks */
  hs_object obj = pack_and_decode(vds_id, /* max_depth = */ 1, /* data_size_limit = */ SIZE_MAX, buffer_size);

  /* Check the dataset values */
  verify(obj.type == HS_DATASET);
  verify(obj.dataset.data->ndarray.rank == 1);
  verify(obj.dataset.data->ndarray.shape[0] == (size_t) nr_elements);
  int *idata = obj.dataset.data->ndarray.data;
  for(int i=0; i<nr_elements; i+=1) {
    if(nr_mappings > 0) {
      verify(idata[i]==i);
    } else {
      verify(idata[i]==-1); /* No mappings, so we get the fill value */
    }
  }

  /* Free decoded object */
  hs_free_object(&obj);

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

  int nr_tests = 8;
  size_t all_nr_mappings[] = {0, 1, 2, 3, 4, 5, 10, 23};
  for(int test_nr=0; test_nr<nr_tests; test_nr+=1) {
    size_t nr_mappings = all_nr_mappings[test_nr];
    printf("Test case with nr_mappings = %d\n", (int) nr_mappings);
    run_test(nr_mappings);
  }
  return 0;
}
