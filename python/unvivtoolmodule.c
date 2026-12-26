/*
  unvivtoolmodule.c - BIGF BIGH BIG4 0xFBC0 decoder/encoder Python module (commonly known as VIV/BIG)
  unvivtool Copyright (C) 2020 and later Benjamin Futasz <https://github.com/bfut>

  Portions copyright, see each source file for more information.

  You may not redistribute this program without its source code.
  README.md may not be removed or altered from any unvivtool redistribution.

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Python.h>

#define STRINGIFY(x) #x
#define MACRO_STRINGIFY(x) STRINGIFY(x)

#define SCL_PY_PRINTF  /* native printf */
#include "../include/SCL/sclpython.h"

#define UVT_UNVIVTOOLMODULE
#define UVT__RESTORE_CWD_IN_UNVIV
#ifndef SCL_DEBUG
#define SCL_DEBUG 0
#endif
#ifndef UVTUTF8
#define UVTUTF8
#endif
#ifndef UVTWWWW
#define UVTWWWW
#endif
#include "../libnfsviv.h"
#define UVT_PY_MaxPathLen LIBNFSVIV_FilenameMaxLen

/* util --------------------------------------------------------------------- */

/*
  Returns new reference at least of length minsz (must be free'd) on success or NULL on failure.
*/
static
char *_uvt_PyBytes_StringAsCString(PyObject * const src, const size_t minsz)
{
  if (!src)
  {
    PyErr_SetString(PyExc_SystemError, "unexpected NULL");
    return NULL;
  }

  char *p = NULL;
  Py_ssize_t size = 0;

  if (PyBytes_AsStringAndSize(src, &p, &size) < 0)
    return NULL;

  if (memchr(p, '\0', (size_t)size))
  {
    PyErr_SetString(PyExc_ValueError, "Argument is not a string");
    return NULL;
  }

  const size_t need = size + 1;
  char *dest = (char *)malloc(LIBNFSVIV_max(minsz, need) * sizeof(*dest));
  if (!dest)
  {
    PyErr_NoMemory();
    return NULL;
  }

  memcpy(dest, p, (size_t)size);
  dest[size] = '\0';
  return dest;
}

/* Returns -1 on failure. */
static
int _uvt_PyDict_set_steal(PyObject *dict, const char *key, PyObject *val)
{
  if (!dict || !val)
    return -1;
  int rc = PyDict_SetItemString(dict, key, val);
  Py_DECREF(val);
  return rc;
}

#ifdef _WIN32
/* Returns 0 if OK, -1 with an exception set. */
static int uvt_check_path(PyObject *path)
{
  const char *s = PyBytes_AsString(path);
  if (!s) return -1;
  for (; *s; ++s)
  {
    if ((unsigned char)*s > 0x7F)
    {
      PyErr_SetString(PyExc_ValueError, "non-ASCII paths are not supported on Windows");
      return -1;
    }
  }
  return 0;
}
#endif

/* data analysis ---------------------------------------------------------------------------------------------------- */

/* Returns Python dictionary with UVT_Directory and list of valid or all filenames. */
static
PyObject *get_info(PyObject *self, PyObject *args, PyObject *kwargs)
{
  (void)self;
  int retv = 0;
  PyObject *retv_obj = NULL;
  PyObject *list_ = NULL;
  char *viv_name = NULL;
  PyObject *viv_name_obj = NULL;
  UVT_UnvivVivOpt opt;
  int opt_invalidentries = 0;  /* export info for invalid entries */
  UVT_Directory vd;
  char **filelist = NULL;
  int list_len = 0;
  PyObject *list_offset = NULL;
  PyObject *list_filesize = NULL;
  PyObject *list_fn_len_ = NULL;
  PyObject *list_fn_ofs_ = NULL;
  PyObject *list_validity = NULL;
  static const char *keywords[] = { "path", "verbose", "direnlen", "fnhex", "invalid", NULL };
  memset(&opt, 0, sizeof(opt));
  memset(&vd, 0, sizeof(vd));

  if (!PyArg_ParseTupleAndKeywords(args, kwargs, "O&|$pipp:get_info",
                                   (char **)keywords,
                                   PyUnicode_FSConverter, &viv_name_obj,
                                   &opt.verbose, &opt.direnlenfixed, &opt.filenameshex, &opt_invalidentries))
  {
    return NULL;
  }

  viv_name = _uvt_PyBytes_StringAsCString(viv_name_obj, 1);
  Py_DECREF(viv_name_obj);
  if (!viv_name)  goto done_get_info;

  if (opt.direnlenfixed != 0)
    opt.direnlenfixed = LIBNFSVIV_Clamp_opt_direnlenfixed(opt.direnlenfixed, opt.verbose);
  opt.filenameshex = LIBNFSVIV_Fix_opt_filenameshex(opt.filenameshex, opt.direnlenfixed);

  /* Workload */
  SCL_log("UVT path: %s %p\n", viv_name, viv_name);
  SCL_log("UVT path sz: %d\n", LIBNFSVIV_GetFilesize(viv_name));
  LIBNFSVIV_PrintUnvivVivOpt(opt);
  SCL_log("UVT opt_invalidentries: %d\n", opt_invalidentries);
  SCL_log("UVT LIBNFSVIV_IsFile: %d\n", LIBNFSVIV_IsFile(viv_name));
  const int viv_format = LIBNFSVIV_GetVivVersion_FromPath(viv_name);
  SCL_log("UVT viv_format: %d\n", viv_format);

  if (!viv_format)
  {
    PyErr_SetString(PyExc_FileNotFoundError, "Cannot read file");
    goto done_get_info;
  }

  // Py_BEGIN_ALLOW_THREADS
  if (viv_format != 1)
    retv = !!LIBNFSVIV_GetVivDirectory(&vd, viv_name, &opt);
  else
    retv = !!SCL_GetwwwwInfo(&vd, viv_name, opt.verbose);
  // Py_END_ALLOW_THREADS

  /* handle formats:

    BIGF BIGH BIG4 wwww: "<format>", full dictionary
    0x8000FBC0: "C0FB", full dictionary
    invalid utf8/printable: Py_None, othw. empty dictionary
    invalid non-printable: Py_None, othw. empty dictionary
    null: Py_None, othw. empty dictionary
  */

  /* Unknown format: Valid file but is not BIGF BIGH BIG4 C0FB wwww; returns {format: None|"string" } */
  if (retv == 0 && viv_format < 0)
  {
    PyObject *fmt_ = NULL;
    const char *fmt_s = (LIBNFSVIV_IsPrintString(vd.format, 4) == 4) ? vd.format : NULL;
    if (fmt_s)
    {
      fmt_ = PyUnicode_FromStringAndSize(fmt_s, 4);
    }
    else
    {
#if 0
      /* not in cp39 stable abi */
      fmt_ = Py_NewRef(Py_None);
#else
      Py_INCREF(Py_None);
      fmt_ = Py_None;
#endif
    }

    retv_obj = PyDict_New();
    if (!retv_obj)
    {
      if (!PyErr_Occurred())  PyErr_NoMemory();
      Py_XDECREF(fmt_);
      goto done_get_info;
    }

    if (fmt_ && 0 <= _uvt_PyDict_set_steal(retv_obj, "format", fmt_))
    {
      retv = 1;
    }
    else
    {
      Py_XDECREF(retv_obj);
      retv_obj = NULL;
      if (!PyErr_Occurred())  PyErr_SetString(PyExc_RuntimeError, "Cannot get format");
    }

    goto done_get_info;
  }  /* Handle: ... */


#if SCL_DEBUG > 0
  LIBNFSVIV_ValidateVivDirectory(&vd);  // debug
  SCL_log("UVT vd.format: %s\n", LIBNFSVIV_GetVivVersionString(LIBNFSVIV_GetVivVersion_FromBuf(vd.format)));
  LIBNFSVIV_UVT_DirEntrPrint(&vd, opt_invalidentries);
  fflush(0);
#endif

  if (retv != 1)  goto done_get_info;

  filelist = LIBNFSVIV_VivDirectoryToFileList(&vd, viv_name, opt_invalidentries);
  if (!filelist)
  {
    PyErr_SetString(PyExc_Exception, "Cannot get filelist");
    retv = 0;
    goto done_get_info;
  }

  /* Create dictionary object */
  {
    retv_obj = PyDict_New();
    if (!retv_obj)
    {
      PyErr_NoMemory();
      retv = 0;
      goto done_get_info;
    }

    const char *fmt_s = LIBNFSVIV_GetVivVersionString(LIBNFSVIV_GetVivVersion_FromBuf(vd.format));  /* invalid format is handled above */
    PyObject *fmt_ = fmt_s ? PyUnicode_FromString(fmt_s) : NULL;
    if (!fmt_s || !fmt_)
    {
      Py_XDECREF(fmt_);
      PyErr_NoMemory();
      retv = 0;
      goto done_get_info;
    }

    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "format", fmt_);
    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "__state", Py_BuildValue("b", vd.__padding[0] & 0xE));
    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "alignfofs", Py_BuildValue("i", LIBNFSVIV_GetBitIndex(vd.__padding[0] >> 4)));
    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "size", Py_BuildValue("i", vd.h_filesize));
    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "count_dir_entries", Py_BuildValue("i", vd.num_direntries));
    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "count_dir_entries_true", Py_BuildValue("i", vd.num_direntries_true));
    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "header_size", Py_BuildValue("i", vd.header_size));
    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "header_size_true", Py_BuildValue("i", vd.viv_hdr_size_true));

    if (retv != 1)  goto done_get_info;
  }

  /*
    Create list object, add to dictionary object
  */
  /* From (filelist != NULL) follows (sz > 0), per LIBNFSVIV_VivDirectoryToFileList() */
  while (filelist[list_len])
    ++list_len;

  list_ = PyList_New(list_len);
  if (!list_)
  {
    PyErr_NoMemory();
    retv = 0;
    goto done_get_info;
  }

  for (int i = 0; i < list_len; i++)  /* do nothing for list of length zero */
  {
    PyObject *item_ = NULL;
    if (!opt.filenameshex)
    {
      if (LIBNFSVIV_IsPrintString(filelist[i], vd.buffer[i].e_fname_len_) == vd.buffer[i].e_fname_len_)
        item_ = PyUnicode_FromStringAndSize(filelist[i], vd.buffer[i].e_fname_len_);
      else
#if 0
        /* not in cp39 stable abi */
        item_ = Py_NewRef(Py_None);
#else
      {
        Py_INCREF(Py_None);
        item_ = Py_None;
      }
#endif
    }
    else  /* filenames as hex */
    {
      item_ = PyBytes_FromStringAndSize(filelist[i], vd.buffer[i].e_fname_len_);
    }

    if (!item_)
    {
      if (!PyErr_Occurred())  PyErr_NoMemory();
      retv = 0;
      goto done_get_info;
    }

    if (PyList_SetItem(list_, i, item_) < 0)
    {
      PyErr_SetString(PyExc_MemoryError, "Cannot set item");
      retv = 0;
      goto done_get_info;
    }
  }  /* for i */

  if (_uvt_PyDict_set_steal(retv_obj, "files", list_) < 0)
  {
    list_ = NULL;  /* stolen/decref'd by _uvt_PyDict_set_steal */
    retv = 0;
    goto done_get_info;
  }
  list_ = NULL;

  list_offset = PyList_New(list_len);
  list_filesize = PyList_New(list_len);
  list_fn_len_ = PyList_New(list_len);
  list_fn_ofs_ = PyList_New(list_len);
  list_validity = PyList_New(list_len);
  if (!list_offset || !list_filesize || !list_fn_len_ || !list_fn_ofs_ || !list_validity)
  {
    PyErr_NoMemory();
    retv = 0;
    goto done_get_info;
  }

  for (int i = 0; i < list_len; i++)
  {
    PyObject *tmp1 = Py_BuildValue("i", vd.buffer[i].e_offset);
    PyObject *tmp2 = Py_BuildValue("i", vd.buffer[i].e_filesize);
    PyObject *tmp3 = Py_BuildValue("i", vd.buffer[i].e_fname_len_);
    PyObject *tmp4 = Py_BuildValue("i", vd.buffer[i].e_fname_ofs_);
    PyObject *tmp5 = Py_BuildValue("i", SCL_BITMAP_IsSet(vd.bitmap, i));
    if (!tmp1 || !tmp2 || !tmp3 || !tmp4 || !tmp5)
    {
      Py_XDECREF(tmp1);
      Py_XDECREF(tmp2);
      Py_XDECREF(tmp3);
      Py_XDECREF(tmp4);
      Py_XDECREF(tmp5);
      PyErr_NoMemory();
      retv = 0;
      goto done_get_info;
    }
    retv &= 0 == PyList_SetItem(list_offset, i, tmp1);
    retv &= 0 == PyList_SetItem(list_filesize, i, tmp2);
    retv &= 0 == PyList_SetItem(list_fn_len_, i, tmp3);
    retv &= 0 == PyList_SetItem(list_fn_ofs_, i, tmp4);
    retv &= 0 == PyList_SetItem(list_validity, i, tmp5);
    if (!retv)  goto done_get_info;
  }  /* for i */

  retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "files_offsets", list_offset);
  retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "files_sizes", list_filesize);
  retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "files_fn_lens", list_fn_len_);
  retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "files_fn_ofs", list_fn_ofs_);
  retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "validity", list_validity);
  /* DEPRECATED, available through unvivtool 3.49 */
  if (retv)
  {
    Py_INCREF(list_validity);
    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "bitmap", list_validity);
  }
  if (retv)
  {
    Py_INCREF(list_validity);
    retv &= 0 == _uvt_PyDict_set_steal(retv_obj, "validity_bitmap", list_validity);
  }

  list_offset = NULL;
  list_filesize = NULL;
  list_fn_len_ = NULL;
  list_fn_ofs_ = NULL;
  list_validity = NULL;

done_get_info:
  free(filelist);
  LIBNFSVIV_UVT_DirectoryRelease(&vd);
  free(viv_name);
  Py_XDECREF(list_);
  if (!retv || PyErr_Occurred())
  {
    Py_XDECREF(list_offset);
    Py_XDECREF(list_filesize);
    Py_XDECREF(list_fn_len_);
    Py_XDECREF(list_fn_ofs_);
    Py_XDECREF(list_validity);
    Py_XDECREF(retv_obj);
    if (!PyErr_Occurred())  PyErr_SetString(PyExc_RuntimeError, "Cannot read archive directory");
  }

  if (PyErr_Occurred())  return NULL;
  return retv_obj;
}

/* decoder/encoder -------------------------------------------------------------------------------------------------- */

static
PyObject *unviv(PyObject *self, PyObject *args, PyObject *kwargs)
{
  (void)self;
  int retv = 0;
  char *viv_name = NULL;
  PyObject *viv_name_obj = NULL;
  char *outpath = NULL;
  PyObject *outpath_obj = NULL;
  int request_file_idx = 0;
  char *request_file_name = NULL;
  PyObject *request_file_name_obj = NULL;
  UVT_UnvivVivOpt opt;
  static const char *keywords[] = { "viv", "dir",
                                    "fileidx", "filename",
                                    "dry", "verbose", "direnlen", "fnhex",
                                    "overwrite", NULL };

  memset(&opt, 0, sizeof(opt));

  if (!PyArg_ParseTupleAndKeywords(args, kwargs, "O&O&|$iO&ppipi:unviv",
                                   (char **)keywords,
                                   PyUnicode_FSConverter, &viv_name_obj, PyUnicode_FSConverter, &outpath_obj,
                                   &request_file_idx, PyUnicode_FSConverter, &request_file_name_obj,
                                   &opt.dryrun, &opt.verbose, &opt.direnlenfixed, &opt.filenameshex,
                                   &opt.overwrite))
  {
    return NULL;
  }

  viv_name = _uvt_PyBytes_StringAsCString(viv_name_obj, LIBNFSVIV_FilenameMaxLen);
  if (!viv_name)  goto done_unviv;

  outpath = _uvt_PyBytes_StringAsCString(outpath_obj, LIBNFSVIV_FilenameMaxLen);
  if (!outpath)  goto done_unviv;

  if (opt.dryrun)  opt.verbose = 1;

  if (request_file_name_obj)
  {
    request_file_name = PyBytes_AsString(request_file_name_obj);
    if (!request_file_name)  goto done_unviv;
    if (opt.verbose)  PySys_WriteStdout("Requested file: %s\n", request_file_name);
  }

  if (opt.verbose && request_file_idx > 0 && !request_file_name)  PySys_WriteStdout("Requested file at index: %d\n", request_file_idx);

  if (!LIBNFSVIV_IsFile(viv_name))
  {
    PyErr_SetString(PyExc_FileNotFoundError, "Cannot open viv: no such file or directory");
    goto done_unviv;
  }

  if (opt.direnlenfixed != 0)
    opt.direnlenfixed = LIBNFSVIV_Clamp_opt_direnlenfixed(opt.direnlenfixed, opt.verbose);
  opt.filenameshex = LIBNFSVIV_Fix_opt_filenameshex(opt.filenameshex, opt.direnlenfixed);

  // Py_BEGIN_ALLOW_THREADS
  retv = LIBNFSVIV_Unviv(viv_name, outpath, request_file_idx, request_file_name, &opt);
  // Py_END_ALLOW_THREADS

  if (opt.verbose)
  {
    if (retv == 1)
      PySys_WriteStdout("Decoder successful.\n");
    else
      PySys_WriteStdout("Decoder failed.\n");
  }

done_unviv:
  free(outpath);
  free(viv_name);
  Py_XDECREF(request_file_name_obj);
  Py_XDECREF(outpath_obj);
  Py_DECREF(viv_name_obj);

  if (PyErr_Occurred())  return NULL;
  return PyLong_FromLong(retv);
}

static
PyObject *viv(PyObject *self, PyObject *args, PyObject *kwargs)
{
  (void)self;
  int i;
  int retv = 0;
  char *viv_name = NULL;
  PyObject *viv_name_obj = NULL;
  char **infiles_paths = NULL;
  PyObject *infiles_paths_obj;
  char *pool = NULL;  /* one buffer holding all input paths */
  PyObject *encoded = NULL;  /* private list of bytes objects */
  PyObject *paths = NULL;  /* private snapshot of infiles */
  Py_ssize_t n;
  UVT_UnvivVivOpt opt;
  char *opt_requestfmt_ptr = NULL;
  int count_infiles = 1;
  size_t total = 0;
  size_t ofs = 0;
  static const char *keywords[] = { "viv", "infiles", "dry", "verbose",
                                    "format", "endian", "direnlen", "fnhex", "faithful", "alignfofs", NULL };

  memset(&opt, 0, sizeof(opt));
  opt.requestendian = 0xE;
  memcpy(opt.requestfmt, "BIGF", 5);

  if (!PyArg_ParseTupleAndKeywords(args, kwargs, "O&O|$ppsiippi:viv",
                                   (char **)keywords,
                                   PyUnicode_FSConverter, &viv_name_obj,
                                   &infiles_paths_obj,
                                   &opt.dryrun, &opt.verbose,
                                   &opt_requestfmt_ptr, &opt.requestendian,
                                   &opt.direnlenfixed, &opt.filenameshex,
                                   &opt.faithfulencode, &opt.alignfofs))
  {
    return NULL;
  }

  if (opt.requestendian != 0xE && opt.requestendian != 0xC && opt.requestendian != 0x0)
  {
    PyErr_SetString(PyExc_ValueError, "expects endian in {0xE, 0xC, 0x0}");
    goto done_viv;
  }

  if (opt.dryrun)  opt.verbose = 1;

  if (opt.direnlenfixed != 0)
    opt.direnlenfixed = LIBNFSVIV_Clamp_opt_direnlenfixed(opt.direnlenfixed, opt.verbose);
  opt.filenameshex = LIBNFSVIV_Fix_opt_filenameshex(opt.filenameshex, opt.direnlenfixed);

  viv_name = _uvt_PyBytes_StringAsCString(viv_name_obj, 1);
  if (!viv_name)  goto done_viv;

  if (opt_requestfmt_ptr)
  {
    if (strlen(opt_requestfmt_ptr) != 4 || LIBNFSVIV_GetVivVersion_FromBuf(opt_requestfmt_ptr) <= 0)
    {
      PyErr_SetString(PyExc_ValueError, "Invalid format (expects 'BIGF', 'BIGH', 'BIG4', 'C0FB' or 'wwww')");
      goto done_viv;
    }
    memcpy(opt.requestfmt, opt_requestfmt_ptr, 5);
    if (opt.verbose)  PySys_WriteStdout("Requested format: %.4s\n", opt.requestfmt);
  }

  if (PyUnicode_Check(infiles_paths_obj) || PyBytes_Check(infiles_paths_obj))
  {
    PyErr_SetString(PyExc_TypeError, "infiles must be an iterable of paths, not a single path");
    goto done_viv;
  }

  paths = PySequence_List(infiles_paths_obj);
  if (!paths)  goto done_viv;

  n = PyList_Size(paths);
  if (n >= INT_MAX)
  {
    PyErr_SetString(PyExc_OverflowError, "too many input files");
    goto done_viv;
  }
  count_infiles = (int)n;

  encoded = PyList_New(count_infiles);
  if (!encoded)  goto done_viv;

  /* Encode each path once, so sizing and copying see the same data */
  for (i = 0; i < count_infiles; i++)
  {
    PyObject *bytes;
    PyObject *item = PyList_GetItem(paths, i);  /* borrowed */
    if (!item || !PyUnicode_FSConverter(item, &bytes))  goto done_viv;
    total += (size_t)PyBytes_Size(bytes) + 1;
    PyList_SetItem(encoded, i, bytes);  /* steals the reference */
  }  /* for i */

  infiles_paths = (char **)malloc((count_infiles + 1) * sizeof(*infiles_paths));
  pool = (char *)malloc(total ? total : 1);
  if (!infiles_paths || !pool)
  {
    PyErr_NoMemory();
    goto done_viv;
  }

  for (i = 0; i < count_infiles; i++)
  {
    PyObject *bytes = PyList_GetItem(encoded, i);
    size_t len = (size_t)PyBytes_Size(bytes) + 1;  /* includes NUL */
    memcpy(pool + ofs, PyBytes_AsString(bytes), len);
    infiles_paths[i] = pool + ofs;
    ofs += len;
  }
  infiles_paths[count_infiles] = NULL;

  // Py_BEGIN_ALLOW_THREADS
  retv = LIBNFSVIV_Viv(viv_name, infiles_paths, count_infiles, &opt);
  // Py_END_ALLOW_THREADS

  if (opt.verbose)
  {
    if (retv == 1)
      PySys_WriteStdout("Encoder successful.\n");
    else
      PySys_WriteStdout("Encoder failed.\n");
  }

done_viv:
  free(pool);
  free(infiles_paths);
  free(viv_name);
  Py_XDECREF(encoded);
  Py_XDECREF(paths);
  Py_DECREF(viv_name_obj);

  if (PyErr_Occurred())  return NULL;
  return PyLong_FromLong(retv);
}

static
PyObject *update(PyObject *self, PyObject *args, PyObject *kwargs)
{
  (void)self;
  int retv = 0;
  char *viv_name = NULL;
  PyObject *viv_name_obj = NULL;
  char *infile_path = NULL;
  PyObject *infile_path_obj = NULL;
  int request_file_idx = 0;
  char *request_file_name = NULL;
  PyObject *request_entry_obj = NULL;
  char *viv_name_out = NULL;
  PyObject *viv_name_out_obj = NULL;
  UVT_UnvivVivOpt opt;
  static const char *keywords[] = { "inpath", "infile", "entry",
                                    "outpath",
                                    "insert", "replace_filename",
                                    "dry", "verbose", "direnlen", "fnhex", "faithful", "alignfofs", NULL };

  memset(&opt, 0, sizeof(opt));

  if (!PyArg_ParseTupleAndKeywords(args, kwargs, "O&O&O|$O&ipppippi:viv",
                                   (char **)keywords,
                                   PyUnicode_FSConverter, &viv_name_obj, PyUnicode_FSConverter, &infile_path_obj,
                                   &request_entry_obj,
                                   PyUnicode_FSConverter, &viv_name_out_obj,
                                   &opt.insert,
                                   &opt.replacefilename,
                                   &opt.dryrun, &opt.verbose,
                                   &opt.direnlenfixed, &opt.filenameshex,
                                   &opt.faithfulencode, &opt.alignfofs))
  {
    return NULL;
  }

#ifdef _WIN32  /* hotfix */
  if (uvt_check_path(viv_name_obj) < 0 ||
      uvt_check_path(infile_path_obj) < 0 ||
      (viv_name_out_obj && uvt_check_path(viv_name_out_obj) < 0))
  {
    goto done_update;
  }
#endif

  viv_name = _uvt_PyBytes_StringAsCString(viv_name_obj, 4096);
  Py_DECREF(viv_name_obj);
  viv_name_obj = NULL;
  if (!viv_name)  goto done_update;

  if (opt.dryrun)  opt.verbose = 1;

  {
    infile_path = _uvt_PyBytes_StringAsCString(infile_path_obj, 1);
    Py_DECREF(infile_path_obj);
    infile_path_obj = NULL;
    if (!infile_path)  goto done_update;

    SCL_log("UVT viv_name: %s\n", viv_name);
    SCL_log("UVT infile_path: %s\n", infile_path);

    /* Get str|integer argument */
    if (PyUnicode_Check(request_entry_obj))
    {
#if 0
      /* PyUnicode_AsUTF8AndSize() entered Py_LIMITED_API >= 0x030A0000 (3.10) */
      Py_ssize_t len;
      const char *p = PyUnicode_AsUTF8AndSize(request_entry_obj, &len);
      if (!p)
      {
        PyErr_NoMemory();
        goto done_update;
      }
#else
      PyObject *utf8_bytes = PyUnicode_AsUTF8String(request_entry_obj);
      if (!utf8_bytes)
      {
        PyErr_SetString(PyExc_MemoryError, "Cannot get string");
        goto done_update;
      }
      char *p = NULL;
      Py_ssize_t len = 0;
      if (PyBytes_AsStringAndSize(utf8_bytes, &p, &len) < 0)
      {
        PyErr_SetString(PyExc_MemoryError, "Cannot get string");
        Py_DECREF(utf8_bytes);
        goto done_update;
      }
#endif
      request_file_name = (char *)calloc(LIBNFSVIV_clamp(UVT_PY_MaxPathLen, 1, len + 1) * sizeof(*request_file_name), 1);
      if (!request_file_name)
      {
        PyErr_NoMemory();
        goto done_update;
      }
      memcpy(request_file_name, p, len);
      request_file_name[len] = '\0';
    }
    else if (PyLong_CheckExact(request_entry_obj))
    {
      request_file_idx = PyLong_AsLong(request_entry_obj);
    }
    else
    {
      PyErr_SetString(PyExc_TypeError, "Expects integer or string");
      goto done_update;
    }
    Py_DECREF(request_entry_obj);
    request_entry_obj = NULL;

    SCL_log("UVT request_file_name: %s\n", request_file_name);
    SCL_log("UVT request_file_idx: %d\n", request_file_idx);

    // if (viv_name_out_obj && PyUnicode_Check(viv_name_out_obj))
    if (viv_name_out_obj)
    {
      viv_name_out = _uvt_PyBytes_StringAsCString(viv_name_out_obj, 4096);
      Py_DECREF(viv_name_out_obj);
      viv_name_out_obj = NULL;
      if (!viv_name_out)  goto done_update;
    }
    SCL_log("UVT viv_name_out: %s\n", viv_name_out);
    SCL_log("\n");

    opt.insert = 0;  /* only replace supported */
    retv = LIBNFSVIV_Update(viv_name, viv_name_out,
                            request_file_idx, request_file_name,
                            infile_path,
                            &opt);

    if (opt.verbose)
    {
      if (retv == 1)
        PySys_WriteStdout("Update successful.\n");
      else
        PySys_WriteStdout("Update failed.\n");
    }
  }

done_update:
  free(viv_name);
  free(viv_name_out);
  free(infile_path);
  free(request_file_name);
  Py_XDECREF(viv_name_obj);
  Py_XDECREF(infile_path_obj);
  Py_XDECREF(viv_name_out_obj);
  Py_XDECREF(request_entry_obj);

  if (PyErr_Occurred())  return NULL;
  return PyLong_FromLong(retv);
}

/* doc -------------------------------------------------------------------------------------------------------------- */

PyDoc_STRVAR(
  m_doc,
  "BIGF BIGH BIG4 decoder/encoder (commonly known as VIV/BIG)\n"
  "\n"
  "Functions\n"
  "---------\n"
  "get_info() -- get archive header and filenames\n"
  "unviv() -- decode and extract archive\n"
  "update() -- replace file in archive\n"
  "viv() -- encode files in new archive\n"
);

PyDoc_STRVAR(
  get_info__doc__,
  " |  get_info(path, verbose=False, direnlen=0, fnhex=False, invalid=False)\n"
  " |      Return dictionary of archive header info and list of filenames.\n"
  " |\n"
  " |      Parameters\n"
  " |      ----------\n"
  " |      path : str, os.PathLike object\n"
  " |          Absolute or relative, path/to/archive.viv\n"
  " |      verbose : bool, optional\n"
  " |          Verbose output.\n"
  " |      direnlen : int, optional\n"
  " |          If >= 10, set as fixed archive directory entry length.\n"
  " |      fnhex : bool, optional\n"
  " |          If True, interpret filenames as Base16/hexadecimal.\n"
  " |          Use for non-printable filenames in archive. Keeps\n"
  " |          leading/embedded null bytes.\n"
  " |      invalid : bool, optional\n"
  " |          If True, export all directory entries, even if invalid.\n"
  " |\n"
  " |      Returns\n"
  " |      -------\n"
  " |      header : dictionary\n"
  " |          The only guaranteed entry is \"format\" with a string or None.\n"
  " |          Filenames list will be empty if the directory has zero (valid) entries.\n"
  " |\n"
  " |      Raises\n"
  " |      ------\n"
  " |      FileNotFoundError\n"
  " |      MemoryError\n"
  " |      Exception\n"
);

PyDoc_STRVAR(
  update__doc__,
  " |  update(inpath, infile, entry, outpath=None, insert=0, replace_filename=False, dry=False, verbose=False, direnlen=0, fnhex=False, faithful=False)\n"
  " |      Replace file in archive.\n"
  " |\n"
  " |      Parameters\n"
  " |      ----------\n"
  " |      inpath : str, os.PathLike object\n"
  " |          Absolute or relative, path/to/archive.viv\n"
  " |      infile : str, os.PathLike object\n"
  " |          Absolute or relative, path/to/file.ext\n"
  " |      entry : str, int\n"
  " |          Name of target entry or 1-based index of target entry.\n"
  " |      outpath : str, os.PathLike object, optional\n"
  " |          Absolute or relative, path/to/output_archive.viv\n"
  " |          If empty, overwrite vivpath.\n"
  " |      insert : int, optional\n"
  /* " |          If  > 0, insert file at specified index.\n" */
  " |          If == 0, replace specified file.\n"
  /* " |          If  < 0, remove file at specified index.\n" */
  " |      replace_filename : bool, optional\n"
  " |          If True, and infile is a path/to/file.ext, the entry filename will be changed to file.ext\n"
  " |      dry : bool, optional\n"
  " |          If True, perform dry run: run all format checks and print\n"
  " |          archive contents, do not write to disk.\n"
  " |      verbose : bool, optional\n"
  " |          Verbose output.\n"
  " |      direnlen : int, optional\n"
  " |          If >= 10, set as fixed archive directory entry length.\n"
  " |      fnhex : bool, optional\n"
  " |          If True, interpret filenames as Base16/hexadecimal.\n"
  " |          Use for non-printable filenames in archive. Keeps\n"
  " |          leading/embedded null bytes.\n"
  " |      faithful : bool, optional\n"
  " |          If False, ignore invalid entries (default behavior).\n"
  " |          If True, replace any directory entries, even if invalid.\n"
  " |      alignfofs : int, optional\n"
  " |          Align file offsets to given power-of-two boundary.\n"
  " |          Defaults to 0 (force no alignment). Otherwise takes\n"
  " |          -1 (keep detected alignment), 2|4|8|16 (force alignment)\n"
  " |\n"
  " |      Returns\n"
  " |      -------\n"
  " |      {0, 1}\n"
  " |          1 on success.\n"
  " |\n"
  " |      Raises\n"
  " |      ------\n"
  " |      FileNotFoundError\n"
  " |      MemoryError\n"
  " |      TypeError\n"
  " |      Exception\n"
);

PyDoc_STRVAR(
  unviv__doc__,
  " |  unviv(viv, dir, direnlen=0, fileidx=None, filename=None, fnhex=False, dry=False, verbose=False, overwrite=0)\n"
  " |      Decode and extract archive. Accepts BIGF, BIGH, BIG4, 0x8000FBC0, and wwww.\n"
  " |\n"
  " |      Parameters\n"
  " |      ----------\n"
  " |      viv : str, os.PathLike object\n"
  " |          Absolute or relative, path/to/archive.viv\n"
  " |      dir : str, os.PathLike object\n"
  " |          Absolute or relative, path/to/output/directory\n"
  " |      direnlen : int, optional\n"
  " |          If >= 10, set as fixed archive directory entry length.\n"
  " |      fileidx : int, optional\n"
  " |          Extract file at given 1-based index.\n"
  " |      filename : str, optional\n"
  " |          Extract file 'filename' (cAse-sEnsitivE) from archive.\n"
  " |          Overrides the fileidx parameter.\n"
  " |      fnhex : bool, optional\n"
  " |          If True, interpret filenames as Base16/hexadecimal.\n"
  " |          Use for non-printable filenames in archive. Keeps\n"
  " |          leading/embedded null bytes.\n"
  " |      dry : bool, optional\n"
  " |          If True, perform dry run: run all format checks and print\n"
  " |          archive contents, do not write to disk.\n"
  " |      verbose : bool, optional\n"
  " |          Verbose output.\n"
  " |      overwrite : int, optional\n"
  " |          If == 0, warns and attempts overwriting existing files. (default)\n"
  " |          If == 1, attempts renaming existing files, skips on failure.\n"
  " |\n"
  " |      Returns\n"
  " |      -------\n"
  " |      {0, 1}\n"
  " |          1 on success.\n"
  " |\n"
  " |      Raises\n"
  " |      ------\n"
  " |      FileNotFoundError\n"
  " |      MemoryError\n"
  " |      TypeError\n"
);

PyDoc_STRVAR(
  viv__doc__,
  " |  viv(viv, infiles, dry=False, verbose=False, format=\"BIGF\", endian=0xE, direnlen=0, fnhex=False, faithful=False)\n"
  " |      Encode files to new archive in BIGF, BIGH, BIG4, 0x8000FBC0 or wwww format.\n"
  " |      Skips given input paths that cannot be opened.\n"
  " |\n"
  " |      Parameters\n"
  " |      ----------\n"
  " |      viv : str, os.PathLike object\n"
  " |          Absolute or relative, path/to/output.viv\n"
  " |      infiles : list of str, list of os.PathLike objects\n"
  " |          List of absolute or relative, paths/to/input/files.ext\n"
  " |      dry : bool\n"
  " |          If True, perform dry run: run all format checks and print\n"
  " |          archive contents, do not write to disk.\n"
  " |      verbose : bool\n"
  " |          If True, print archive contents.\n"
  " |      format : str, optional\n"
  " |          Expects \"BIGF\", \"BIGH\", \"BIG4\", \"C0FB\" or \"wwww\" .\n"
  " |      endian : int, char, optional\n"
  " |          Defaults to 0xE for BIGF and BIGH, and 0xC for BIG4.\n"
  " |          Only use for the rare occurence where BIGF has to be 0xC.\n"
  " |      direnlen : int, optional\n"
  " |          If >= 10, set as fixed archive directory entry length.\n"
  " |      fnhex : bool, optional\n"
  " |          If True, decode input filenames from Base16/hexadecimal.\n"
  " |          Use for non-printable filenames in archive. Keeps\n"
  " |          leading/embedded null bytes.\n"
  " |      faithful : bool, optional\n"
  " |      alignfofs : int, optional\n"
  " |          Align file offsets to given power-of-two boundary.\n"
  " |          Defaults to 0 (no alignment). A typical value is 4.\n"
  " |\n"
  " |      Returns\n"
  " |      -------\n"
  " |      {0, 1}\n"
  " |          1 on success.\n"
  " |\n"
  " |      Raises\n"
  " |      ------\n"
  " |      FileNotFoundError\n"
  " |      MemoryError\n"
  " |      TypeError\n"
  " |      ValueError\n"
);

/* ------------------------------------------------------------------------------------------------------------------ */

static
PyMethodDef m_methods[] = {

  {"get_info", (PyCFunction)(void(*)(void))get_info, METH_VARARGS | METH_KEYWORDS, get_info__doc__},
  {"update", (PyCFunction)(void(*)(void))update, METH_VARARGS | METH_KEYWORDS, update__doc__},
  {"unviv",  (PyCFunction)(void(*)(void))unviv, METH_VARARGS | METH_KEYWORDS, unviv__doc__},
  {"viv",    (PyCFunction)(void(*)(void))viv, METH_VARARGS | METH_KEYWORDS, viv__doc__},
  {NULL,     NULL}
};

static
int unvivtool_exec(PyObject *mod)
{
  if (PyModule_AddStringConstant(mod, "__version__", MACRO_STRINGIFY(VERSION_INFO)) < 0)
  {
    return -1;
  }
  return 0;
}

/*
  https://github.com/python/cpython/blob/main/Include/moduleobject.h
*/
static
PyModuleDef_Slot m_slots[] = {
  {Py_mod_exec, unvivtool_exec},
#ifdef Py_GIL_DISABLED
  // {Py_mod_gil, Py_MOD_GIL_USED},  // default even if not specified
  {Py_mod_gil, Py_MOD_GIL_NOT_USED},  // The module is safe to run without an active GIL.
#endif
  {0, NULL}
};

static
PyModuleDef unvivtoolmodule = {
  PyModuleDef_HEAD_INIT,  /* m_base */
  "unvivtool",  /* m_name */
  m_doc,  /* m_doc */
  0,  /* m_size */
  m_methods,  /* m_methods */
  m_slots,  /* m_slots */
  NULL,  /* m_traverse */
  NULL,  /* m_clear */
  NULL  /* m_free */
};

PyMODINIT_FUNC PyInit_unvivtool(void)
{
  return PyModuleDef_Init(&unvivtoolmodule);
}
