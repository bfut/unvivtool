# unvivtool Copyright (C) 2020 and later Benjamin Futasz <https://github.com/bfut>
#
# Portions copyright, see each source file for more information.
#
# You may not redistribute this program without its source code.
# README.md may not be removed or altered from any unvivtool redistribution.
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
"""
  test_update.py
"""
import os
import pathlib
import platform
import shutil
import sys

import pytest

# --------------------------------------
script_path = pathlib.Path(__file__).parent
invivfile = script_path / "in/car.viv"
outdir = script_path / ".out"
request_fileid = 2            # optional
request_filename = "LICENSE"  # optional, overrides request_fileid

if outdir.is_dir():
    shutil.rmtree(outdir)
elif outdir.exists():
    raise FileExistsError(outdir)
try:
    os.mkdir(outdir)
except FileExistsError:
    pass

import unvivtool as uvt

retv = 1

def test_update1():
    print('update1: infiles = ["in/LICENSE", "in/pyproject.toml", "in/ß二", "in/öäü"]'.encode())
    print("Expected result: encode existing files, update idx=2, return 1")
    vivfile = script_path / ".out/car_out_update1.viv"
    vivfile.unlink(True)
    infiles = [ "in/LICENSE", "in/pyproject.toml", "in/ß二" ]
    infiles = [str(script_path / path) for path in infiles]
    for path in infiles:
        assert pathlib.Path(path).is_file()
    retv = uvt.viv(vivfile, infiles, verbose=True)
    assert retv == 1 and vivfile.exists() and len(vivfile.read_bytes()) > 16
    viv_info = uvt.get_info(vivfile)
    print(viv_info)

    # update
    newfile = script_path / "in/car_out.viv"
    assert newfile.exists()
    idx = 2
    retv = uvt.update(vivfile, newfile, idx, replace_filename=False, verbose=True)
    assert retv == 1 and vivfile.exists()
    viv_info = uvt.get_info(vivfile)
    print(viv_info)
    assert vivfile.stat().st_size == viv_info["size"]

@pytest.mark.xfail(sys.platform.startswith("win") or "microsoft" in platform.release().lower(),
                   reason="encoding issues on Windows...")
def test_update2():
    print("Expected result: encode existing files, update idx=1, return 1")
    vivfile = script_path / ".out/car_out_update2.viv"
    vivfile.unlink(True)
    infiles = [ "in/LICENSE", "in/pyproject.toml", "in/ß二" ]
    infiles = [str(script_path / path) for path in infiles]
    for path in infiles:
        assert pathlib.Path(path).is_file()
    retv = uvt.viv(vivfile, infiles, verbose=True)
    assert retv == 1 and vivfile.exists() and len(vivfile.read_bytes()) > 16
    viv_info = uvt.get_info(vivfile)
    print(viv_info)

    #debug
    shutil.copy2(vivfile, vivfile.with_suffix(".bak"))

    # update
    newfile = script_path / "in/öäü"
    assert newfile.exists()
    print(f"newfile={newfile}, sz={newfile.stat().st_size}")
    idx = 1
    retv = uvt.update(vivfile, newfile, idx, replace_filename=True, verbose=True)
    print(f"vivfile={vivfile}, sz={vivfile.stat().st_size}")
    assert retv == 1 and vivfile.exists()
    viv_info = uvt.get_info(vivfile)
    print(viv_info)
    assert vivfile.stat().st_size == viv_info["size"]

def test_update3():
    print('update3: infiles = ["in/LICENSE", "in/pyproject.toml", "in/ß二", "in/öäü"]'.encode())
    print("Expected result: encode existing files, alignfofs=4, update idx=2, return 1")
    alignfofs = 4
    vivfile = script_path / ".out/car_out_update3.viv"
    vivfile.unlink(True)
    infiles = [ "in/LICENSE", "in/pyproject.toml", "in/ß二" ]
    infiles = [str(script_path / path) for path in infiles]
    for path in infiles:
        assert pathlib.Path(path).is_file()
    retv = uvt.viv(vivfile, infiles, verbose=True)
    assert retv == 1 and vivfile.exists() and len(vivfile.read_bytes()) > 16
    viv_info = uvt.get_info(vivfile)
    print(viv_info)

    # update
    newfile = script_path / "in/car_out.viv"
    assert newfile.exists()
    idx = 2
    retv = uvt.update(vivfile, newfile, idx, replace_filename=False, verbose=True, alignfofs=alignfofs)
    assert retv == 1 and vivfile.exists()
    viv_info = uvt.get_info(vivfile)
    print(viv_info)
    assert vivfile.stat().st_size == viv_info["size"]
