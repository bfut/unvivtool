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
  test_smoketest.py
"""
import importlib
import sys

import pytest
import unvivtool as uvt

@pytest.mark.xfail(not hasattr(uvt, "__version__"),
                   reason="missing attribute __version__")
def test_has_attribute_version():
    print(f'importlib.metadata.version("unvivtool")={importlib.metadata.version("unvivtool")}')

    # legacy for fcecodec_blender
    if hasattr(uvt, "__version__"):
        print(f"uvt.__version__={uvt.__version__}")
    else:
        print(f'hasattr(uvt, "__version__")={hasattr(uvt, "__version__")}')
    assert hasattr(uvt, "__version__")

    if sys.version_info.minor >= 14:
        import sysconfig
        print(f'sysconfig.get_config_var("Py_GIL_DISABLED") = {sysconfig.get_config_var("Py_GIL_DISABLED")}')
        print(f'sys._is_gil_enabled() = {sys._is_gil_enabled()}')
