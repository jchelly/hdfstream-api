#include "create_test_file.h"

#include <stdlib.h>
#include <stdio.h>
#include <hdf5.h>
#include <unistd.h>

#include "verify.h"

#define MAX_DIMS 32

/*
  Create an empty,  writable HDF5 file
*/
hid_t create_file(char *filename) {
  hid_t file_id = H5Fcreate(filename, H5F_ACC_TRUNC, H5P_DEFAULT, H5P_DEFAULT);
  verify(file_id>=0);
  return file_id;
}

/*
  Create an empty,  writable HDF5 file with a unique name.
  The template parameter is passed to mkstemp(), must be writable,
  and should end XXXXXX.

  E.g. declare with

  char template[] = "test_file_XXXXXX";
*/
hid_t create_temp_hdf5_file(char *template) {

  /* Create the file. Also updates template string. */
  int fd = mkstemp(template);
  verify(fd!=-1);

  /* Close the file descriptor */
  verify(close(fd)==0);

  /* Create a HDF5 file with the same name */
  hid_t file_id = H5Fcreate(template, H5F_ACC_TRUNC, H5P_DEFAULT, H5P_DEFAULT);
  verify(file_id>=0);

  return file_id;

}

/*
  Create an empty,  writable HDF5 file in memory
*/
hid_t create_file_in_memory(void) {

  hid_t fapl_id = H5Pcreate(H5P_FILE_ACCESS);
  verify(fapl_id>=0);
  H5Pset_fapl_core(fapl_id, (size_t) 1024*1024, false);
  hid_t file_id = H5Fcreate("in_mmeory.hdf5", H5F_ACC_TRUNC, H5P_DEFAULT, fapl_id);
  verify(file_id>=0);
  H5Pclose(fapl_id);
  return file_id;
}

/*
  Write an attribute to an object
*/
void create_attribute(hid_t obj_id, char *name, int rank, hsize_t *dims, hid_t dtype_id, void *buf) {

  /* Create dataspace */
  hid_t dspace_id = H5Screate_simple(rank, dims, NULL);

  /* Create the attribute */
  hid_t attr_id = H5Acreate(obj_id, name, dtype_id, dspace_id, H5P_DEFAULT, H5P_DEFAULT);

  /* Write data */
  H5Awrite(attr_id, dtype_id, buf);

  /* Tidy up */
  H5Aclose(attr_id);
  H5Sclose(dspace_id);
}


/*
  Create a HDF5 test dataset of the specified type
*/
void create_dataset_with_dcpl(hid_t file_id, char *datasetname, int rank, hsize_t *dims, hid_t dtype_id,
                              void (*fill_data)(int , hsize_t *, void *), hid_t dcpl_id) {

  if(dcpl_id < 0)dcpl_id = H5P_DEFAULT;

  /* Get total number of elements in the dataset */
  size_t nr_elements = 1;
  for(int i=0; i<rank; i+=1)
    nr_elements *= dims[i];

  /* Get size of the data type */
  size_t element_size = H5Tget_size(dtype_id);

  /* Allocate data buffer */
  char *data = malloc(nr_elements*element_size);
  verify(data);

  /* Call function to fill the buffer */
  fill_data(rank, dims, data);

  /* Create the dataset and write the array to it */
  hid_t dspace_id = H5Screate_simple(rank, dims, NULL);
  hid_t dataset_id = H5Dcreate(file_id, datasetname, dtype_id, dspace_id,
                               H5P_DEFAULT, dcpl_id, H5P_DEFAULT);
  verify(dataset_id >= 0);
  herr_t err = H5Dwrite(dataset_id, dtype_id, H5S_ALL, H5S_ALL, H5P_DEFAULT, data);
  verify(err>=0);

  /* Tidy up */
  free(data);
  H5Sclose(dspace_id);
  H5Dclose(dataset_id);
}


FILE *create_temp_fd(void) {

  /* Open a temporary file with a unique name */
  char template[] = "test_tmp_XXXXXX";
  int fd = mkstemp(template);
  verify(fd!=-1);

  /* Immediately unlink the file */
  remove(template);

  /* Get a stdio file descriptor */
  FILE *fp = fdopen(fd, "w+");
  verify(fp);

  return fp;
}

/*
  Create a HDF5 virtual dataset with mappings pointing at the specified source.
  Creates roughly equal size mappings along the first dimension.

  If nr_mappings=0 then reading the dataset will return the fill value -1 for
  all elements.
*/
void create_virtual_dataset(hid_t file_id, char *source_name, char *vds_name, size_t nr_mappings) {

  /* Open the source dataset */
  hid_t source_id = H5Dopen(file_id, source_name, H5P_DEFAULT);
  verify(source_id >= 0);

  /* Get the type of the source dataset */
  hid_t source_type = H5Dget_type(source_id);
  verify(source_type >= 0);

  /* Get the dataspace of the source dataset */
  hid_t source_space = H5Dget_space(source_id);
  verify(source_space >= 0);

  /* Set up the dataset creation property list with a virtual layout */
  hid_t create_props = H5Pcreate(H5P_DATASET_CREATE);
  verify(H5Pset_layout(create_props, H5D_VIRTUAL) >= 0);

  /* Set a fill value, in case nr_mappings=0 */
  int fill_value = -1;
  verify(H5Pset_fill_value(create_props, H5T_NATIVE_INT, &fill_value) >= 0);

  /* Get dimensions of the source dataset (must not be scalar) */
  int rank = H5Sget_simple_extent_ndims(source_space);
  verify(rank >= 1);
  verify(rank <= MAX_DIMS);
  hsize_t dims[MAX_DIMS];
  verify(H5Sget_simple_extent_dims(source_space, dims, NULL) == rank);

  /* Create the mappings, if nr_mappings > 0 */
  hsize_t offset = 0;
  for(hsize_t mapping_nr=0; mapping_nr<nr_mappings; mapping_nr+=1) {

    /* Decide mapping size */
    hsize_t mapping_size = dims[0] / ((hsize_t) nr_mappings);
    verify(mapping_size >= 1);

    /* Determine number of elements in this mapping */
    size_t n = mapping_size;
    if(mapping_nr == 0) {
      n += (dims[0] % nr_mappings);
    }

    /* Select elements to map (will use the same selection in source and virtual datasets) */
    hsize_t start[MAX_DIMS];
    hsize_t count[MAX_DIMS];
    start[0] = offset;
    count[0] = n;
    offset += n;
    verify(start[0] < dims[0]);
    verify(start[0]+count[0] <= dims[0]);
    for(int i=1; i<rank; i+=1) {
      start[i] = 0;
      count[i] = dims[i];
    }
    verify(H5Sselect_hyperslab(source_space, H5S_SELECT_SET, start, NULL, count, NULL) >= 0);

    /* Create the mapping */
    verify(H5Pset_virtual(create_props, source_space, ".", source_name, source_space) >= 0);
  }
  if(nr_mappings > 0)verify(offset == dims[0]); /* should include all elements */

  /* Clear the selection */
  verify(H5Sselect_all(source_space) >= 0);

  /* Create the dataset */
  hid_t vds_id = H5Dcreate(file_id, vds_name, source_type, source_space, H5P_DEFAULT, create_props, H5P_DEFAULT);
  verify(vds_id >= 0);

  H5Dclose(vds_id);
  H5Pclose(create_props);
  H5Dclose(source_id);
  H5Sclose(source_space);
  H5Tclose(source_type);
}


/*
  Create a HDF5 virtual dataset with mappings pointing at the specified source.

  This version makes the first mapping reference all elements then the rest
  are zero sized. This can be used for testing because currently the service
  only looks at the number of mappings of a VDS and not the actual mappings.

  If nr_mappings=0 then reading the dataset will return the fill value -1 for
  all elements.
*/
void create_virtual_dataset_simple(hid_t file_id, char *source_name, char *vds_name, size_t nr_mappings) {

  /* Open the source dataset */
  hid_t source_id = H5Dopen(file_id, source_name, H5P_DEFAULT);
  verify(source_id >= 0);

  /* Get the type of the source dataset */
  hid_t source_type = H5Dget_type(source_id);
  verify(source_type >= 0);

  /* Get the dataspace of the source dataset */
  hid_t source_space = H5Dget_space(source_id);
  verify(source_space >= 0);

  /* Set up the dataset creation property list with a virtual layout */
  hid_t create_props = H5Pcreate(H5P_DATASET_CREATE);
  verify(H5Pset_layout(create_props, H5D_VIRTUAL) >= 0);

  /* Set a fill value, in case nr_mappings=0 */
  int fill_value = -1;
  verify(H5Pset_fill_value(create_props, H5T_NATIVE_INT, &fill_value) >= 0);

  /* Create the mappings */
  for(hsize_t mapping_nr=0; mapping_nr<nr_mappings; mapping_nr+=1) {

    /* Select source elements */
    if(mapping_nr == 0) {
      verify(H5Sselect_all(source_space) >= 0);
    } else {
      verify(H5Sselect_none(source_space) >= 0);
    }

    /* Create the mapping */
    verify(H5Pset_virtual(create_props, source_space, ".", source_name, source_space) >= 0);
  }

  /* Clear the selection */
  verify(H5Sselect_all(source_space) >= 0);

  /* Create the dataset */
  hid_t vds_id = H5Dcreate(file_id, vds_name, source_type, source_space, H5P_DEFAULT, create_props, H5P_DEFAULT);
  verify(vds_id >= 0);

  H5Dclose(vds_id);
  H5Pclose(create_props);
  H5Dclose(source_id);
  H5Sclose(source_space);
  H5Tclose(source_type);
}
