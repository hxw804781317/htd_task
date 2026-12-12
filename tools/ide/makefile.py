# -*- coding: utf-8 -*-
import os
import sys

from utils import *
from utils import make_path_relative
import config

makefile = '''phony := all
all:

include config.mk

ifneq ($(MAKE_LIB),1)
TARGET := firmware.elf
include src.mk
endif

$(if $(strip $(HTD_ROOT)),,$(error HTD_ROOT not defined))

include $(HTD_ROOT)/tools/firmware.mk
'''

def TargetMakefile(env):
    project = ProjectInfo(env)
    BSP_ROOT = os.path.abspath(env['BSP_ROOT'])
    HTD_ROOT = os.path.abspath(env['HTD_ROOT'])
    match_bsp = False
    if BSP_ROOT.startswith(HTD_ROOT):
        match_bsp = True

    make = open('config.mk', 'w')
    make.write('BSP_ROOT ?= %s\n' % BSP_ROOT.replace('\\', '/'))
    make.write('HTD_ROOT ?= %s\n' % HTD_ROOT.replace('\\', '/'))
    make.write('\n')

    cross = os.path.abspath(config.EXEC_PATH)
    cross = os.path.join(cross, config.PREFIX)
    make.write('CROSS_COMPILE ?=%s' % cross.replace('\\', '\\\\'))
    make.write('\n')
    make.write('\n')
    make.write('CFLAGS :=%s' % (config.CFLAGS))
    make.write('\n')
    make.write('AFLAGS :=%s' % (config.AFLAGS))
    make.write('\n')
    make.write('LFLAGS :=%s' % (config.LFLAGS))
    make.write('\n')
    if 'CXXFLAGS' in dir(config):
        make.write('CXXFLAGS :=%s' % (config.CXXFLAGS))
        make.write('\n')
    if ('LIBS' in env):
        make.write('EXTERN_LIB := ')
        for tlib in env['LIBS']:
            make.write('-l%s ' % (tlib))
        if ('LIBPATH' in env):
            for tlibpath in env['LIBPATH']:
                make.write('-L%s ' % (tlibpath))
        make.write('\n')

    make.write('\n')
    Files   = project['FILES']
    Headers = project['HEADERS']
    CPPDEFINES = project['CPPDEFINES']
    paths = [os.path.normpath(i) for i in project['CPPPATH']]
    CPPPATH = []
    for path in paths:
        fn = os.path.normpath(path)
        if match_bsp:
            if fn.startswith(BSP_ROOT):
                fn = '$(BSP_ROOT)' + fn.replace(BSP_ROOT, '')
            elif fn.startswith(HTD_ROOT):
                fn = '$(HTD_ROOT)' + fn.replace(HTD_ROOT, '')
        else:
            if fn.startswith(HTD_ROOT):
                fn = '$(HTD_ROOT)' + fn.replace(HTD_ROOT, '')
            elif fn.startswith(BSP_ROOT):
                fn = '$(BSP_ROOT)' + fn.replace(BSP_ROOT, '')
        CPPPATH.append(fn)
    path = ''
    paths = CPPPATH
    for item in paths:
        path += '\t-I%s \\\n' % item

    make.write('CPPPATHS :=')
    if path[0] == '\t': path = path[1:]
    length = len(path)
    if path[length - 2] == '\\': path = path[:length - 2]
    make.write(path)
    make.write('\n')
    make.write('\n')

    defines = ''
    for item in project['CPPDEFINES']:
        defines += ' -D%s' % item
    make.write('DEFINES :=')
    make.write(defines)
    make.write('\n')

    files = Files
    Files = []
    for file in files:
        fn = os.path.normpath(file)
        if match_bsp:
            if fn.startswith(BSP_ROOT):
                fn = '$(BSP_ROOT)' + fn.replace(BSP_ROOT, '')
            elif fn.startswith(HTD_ROOT):
                fn = '$(HTD_ROOT)' + fn.replace(HTD_ROOT, '')
        else:
            if fn.startswith(HTD_ROOT):
                fn = '$(HTD_ROOT)' + fn.replace(HTD_ROOT, '')
            elif fn.startswith(BSP_ROOT):
                fn = '$(BSP_ROOT)' + fn.replace(BSP_ROOT, '')
        Files.append(fn)
        # print(fn)
    src = open('src.mk', 'w')
    files = Files
    src.write('SRC_FILES :=\n')
    for item in files:
        src.write('SRC_FILES +=%s\n' % item.replace('\\', '/'))
    make = open('Makefile', 'w')
    make.write(makefile)
    make.close()
    return
