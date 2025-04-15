#!/usr/bin/env python

import glob
import os
import re
import sys

from os.path import dirname, realpath, basename
import argparse

MAIN_DIR = dirname(dirname(dirname(realpath(__file__))))

TODO_PATTERN = re.compile(r'\s*// TODO:')
DOC_PATTERN = re.compile(r'\s*//')
DOC_PATTERN_START = re.compile(r'\s*/\*')
DOC_PATTERN_END = re.compile(r'.*\*/')
EXPECT_PATTERN = re.compile(r'// expect')

C_FORMAT_LINE = "{0:<15}  {1:>7}  {2:>7}  {3:>7}  {4:>7}  {5:>7}  {6:>7}  {7:>7}"
CUSTOM_FORMAT_LINE = "{0:<15}  {1:>7}  {2:>7}  {3:>7}  {4:>7}  {5:>7}  {6:>7}"

TODO_RECURSIVE_DICT = False

CUSTOM_EXTENSIONS = (".crd", ".wren", ".lua", ".py", ".cmake")
CPP_EXTENSIONS = ("c", "cpp", "h") #, "inc")

def c_metrics(label, directories, todos = None, recursive = True):
    """Reports the metrics of one or more directories of C code."""
    num_files = 0
    num_semicolons = 0
    num_todos = 0
    num_code = 0
    num_docs = 0
    num_empty = 0
    for directory in directories:
        files = []
        for ext in CPP_EXTENSIONS:
            if recursive: files.extend(glob.iglob(directory + "/**/*." + ext, recursive=recursive))
            else: files.extend(glob.iglob(directory + "/*." + ext, recursive=recursive))
        for source_path in files:
            num_files += 1
            with open(source_path, "r", encoding="utf-8") as input:
                comment = False
                line_num = 0
                for line in input:
                    line_num = line_num + 1
                    num_semicolons += line.count(';')
                    match = TODO_PATTERN.match(line)
                    if match:
                        num_todos += 1
                        if todos is None: continue
                        todo_tmp = todos
                        filename = source_path.replace(directory, "")[1:]
                        if TODO_RECURSIVE_DICT:
                            for p in os.path.split(os.path.dirname(filename)):
                                if not p: continue
                                if p not in todo_tmp:
                                    todo_tmp[p] = {}
                                todo_tmp = todo_tmp[p]
                            filename = basename(source_path)
                        if filename not in todos:
                            todo_tmp[filename] = []
                        todo_tmp[filename].append((line_num, line.replace("// TODO:", "").strip()))
                        continue
                    match = DOC_PATTERN.match(line)
                    if match:
                        num_docs += 1
                        continue
                    if DOC_PATTERN_START.match(line):
                        comment = True
                        num_docs += 1
                        continue
                    if DOC_PATTERN_END.match(line):
                        comment = False
                        num_docs += 1
                        continue
                    stripped = line.strip()
                    # Don't count { or } lines since custom's coding style puts them on
                    # their own lines but they don't add anything meaningful to the
                    # length of the program.
                    if stripped == "" or stripped == "{" or stripped == "}":
                        num_empty += 1
                        continue
                    if comment:
                        num_docs += 1
                        continue
                    num_code += 1
    if todos is not None: return
    print(C_FORMAT_LINE.format(
            label, num_files, num_semicolons, num_todos, num_code, num_docs,
            num_empty, num_todos + num_docs + num_empty + num_code))

def custom_metrics(label, directories):
    """Reports the metrics of one or more directories of custom code."""
    num_files = 0
    num_empty = 0
    num_code = 0
    num_todos = 0
    num_expects = 0

    for directory in directories:
        for dir_path, dir_names, file_names in os.walk(directory):
            for file_name in file_names:
                if not file_name.endswith(CUSTOM_EXTENSIONS): continue
                file_path = os.path.join(dir_path, file_name)
                file_path = file_path.replace('\\', '/')
                num_files += 1
                with open(file_path, "r", encoding="utf-8", newline='', errors='replace') as input:
                    data = input.read()
                    lines = re.split('\n|\r\n', data)
                    for line in lines:
                        if line.strip() == "":
                            num_empty += 1
                            continue
                        match = TODO_PATTERN.match(line)
                        if match:
                            num_todos += 1
                            continue
                        match = EXPECT_PATTERN.search(line)
                        if match:
                            num_expects += 1
                            continue
                        num_code += 1

    print(CUSTOM_FORMAT_LINE.format(
            label, num_files, num_todos, num_code, num_expects, num_empty,
            num_todos + num_code + num_expects + num_empty))
    
def iterateDirs(directory, indent):
    for dir in os.listdir(directory):
        if os.path.isdir(os.path.join(directory, dir)):
            c_metrics(indent + dir, [os.path.join(directory, dir)])
            iterateDirs(os.path.join(directory, dir), indent + "  ")

def printMetrics():
    print("------------------------------------------------------------------------------")
    print(C_FORMAT_LINE.format("", "files", "';'", "todos", "code", "comment", "empty", "total"))
    print("------------------------------------------------------------------------------")
    dirs = os.listdir(os.path.join(MAIN_DIR, "src"))
    for dir in dirs:
        src_dir = os.path.join(MAIN_DIR, "src", dir)
        c_metrics(dir, [src_dir])
        if len([dir for dir in os.listdir(src_dir) if os.path.isdir(os.path.join(src_dir, dir))])>0:
            c_metrics("  .", [src_dir], recursive=False)
        iterateDirs(src_dir, "  ")
        print("------------------------------------------------------------------------------")
    print()
    print(CUSTOM_FORMAT_LINE.format("", "files", "todos", "code", "expects", "empty", "total"))
    print("------------------------------------------------------------------------------")
    custom_metrics("crd_core",     [os.path.join(MAIN_DIR, "src", "cardinal")])
    custom_metrics("test",           [os.path.join(MAIN_DIR, "utils", "test")])
    custom_metrics("benchmark", [os.path.join(MAIN_DIR, "utils", "benchmark")])
    custom_metrics("scripts",     [os.path.join(MAIN_DIR, "utils", "scripts")])
    custom_metrics("build",         [os.path.join(MAIN_DIR, "utils", "build")])
    print("------------------------------------------------------------------------------")

def printTodos():
    dirs = os.listdir(os.path.join(MAIN_DIR, "src"))
    todos = {}
    for dir in dirs:
        src_dir = os.path.join(MAIN_DIR, "src", dir)
        todos[dir] = {}
        c_metrics(dir, [src_dir], todos[dir])
    max_len_file = 4
    max_len_proj = 7
    max_len_line = 4
    for (dir, dir_todo) in todos.items():
        if len(dir_todo) == 0: continue
        if len(dir) > max_len_proj: max_len_proj = len(dir)
        for (file, file_todo) in dir_todo.items():
            if len(file) > max_len_file: max_len_file = len(file)
            for (line, todo) in file_todo:
                if len(str(line)) > max_len_line: max_len_line = len(str(line))
    TODO_FORMAT = "{0:<" + str(max_len_proj+1) + "}| {2:<" + str(max_len_line+1) + "}| {1:<" + str(max_len_file+1) + "}| {3}"
    print(TODO_FORMAT.replace("|", " ").format("project", "file", "line", "todo"))
    for (dir, dir_todo) in todos.items():
        if len(dir_todo) == 0: continue
        print("------------------------------------------------------------------------------")
        for (file, file_todo) in dir_todo.items():
            for (line, todo) in file_todo:
                print(TODO_FORMAT.format(dir, file, line, todo))
    print("------------------------------------------------------------------------------")

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description="Metrics and TODOs analyzer.")
    parser.add_argument('--cloc', action='store_true', help="Print metrics of the codebase.")
    parser.add_argument('--todo', action='store_true', help="Print TODOs in the codebase.")
    args = parser.parse_args()
    if args.cloc: printMetrics()
    if args.todo: printTodos()