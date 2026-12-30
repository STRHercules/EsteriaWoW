"""Compile and run the C++ rule tests with whatever C++ compiler is available."""
import glob
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

cxx = shutil.which('g++') or shutil.which('clang++')
for name in ('test_petbankrules', 'test_pethistoryrules', 'test_petrules'):
    src = os.path.join(ROOT, 'tests', name + '.cpp')
    out = os.path.join(tempfile.mkdtemp(), name + '.exe')
    if cxx:
        cmd = [cxx, '-std=c++20', '-Wall', '-I', os.path.join(ROOT, 'src'), src, '-o', out]
    else:
        # MSVC: load the developer environment from vcvars64.bat, then call cl.
        vcvars = sorted(glob.glob(r'C:\Program Files*\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvars64.bat'))
        if not vcvars:
            sys.exit('no C++ compiler found (g++, clang++ or MSVC)')
        cmd = ('call "%s" >nul && cl /nologo /EHsc /std:c++20 /W4 /I "%s" "%s" /Fe:"%s" /Fo:"%s/"'
               % (vcvars[-1], os.path.join(ROOT, 'src'), src, out, os.path.dirname(out).replace(os.sep, '/')))
    subprocess.run(cmd, shell=not cxx, check=True, stdout=subprocess.DEVNULL if not cxx else None)
    subprocess.run([out], check=True)
