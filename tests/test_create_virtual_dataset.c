#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <hdf5.h>

#include "verify.h"
#include "verify_all_closed.h"
#include "create_test_file.h"


static void fill_data(int rank, hsize_t *dims, void *data) {

  int *ptr = (int *) data;

  size_t nr_elements = 1;
  for(int i=0; i<rank; i+=1)
    nr_elements *= dims[i];

  for(size_t i=0; i<nr_elements; i+=1)
    ptr[i] = (int) i;
}


int main(int argc, char *argv[]) {

  (void) argc;
  (void) argv;

  for(int rank=1; rank<5; rank+=1) {
    for(size_t nr_mappings=1; nr_mappings<10; nr_mappings+=1) {
      /* Create an in memory HDF5 file */
      hid_t file_id = create_file_in_memory();

      /* Create a dataset */
      hsize_t dims[] = {100,3,3,3,3};
      create_dataset(file_id, "data", rank, dims, H5T_NATIVE_INT, fill_data);

      /* Create a virtual dataset */
      create_virtual_dataset(file_id, "data", "virtual_data", nr_mappings);

      /* Verify the layout and number of mappings */
      hid_t dset_id = H5Dopen(file_id, "virtual_data", H5P_DEFAULT);
      hid_t plist_id = H5Dget_create_plist(dset_id);
      verify(H5Pget_layout(plist_id) == H5D_VIRTUAL);
      size_t count = 0;
      verify(H5Pget_virtual_count(plist_id, &count) >= 0);
      verify(count == nr_mappings);

      H5Pclose(plist_id);
      H5Dclose(dset_id);
      H5Fclose(file_id);
      verify_all_closed();
    }
  }

  return 0;
}
