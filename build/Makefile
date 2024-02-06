# Basic flags for C
CC = clang
CFLAGS  = -g -Wvarargs -Wall -std=c99 -O2 
# Basic flags for CPP
CCPLUS = clang++
CPPFLAGS  = -g -Wvarargs -Wall -std=c++17 -Ofast -Wno-format-security -Wno-deprecated-declarations
## C++17 only needed for amalgamation 

# Basic include directories
INCLUDES = -I../src/include 
LFLAGS = -L../bin/lib/

# Basic defines
DEFINES_EXPORT = -DKEXPORT -D_CRT_SECURE_NO_WARNINGS
DEFINES_IMPORT = -DKIMPORT -D_CRT_SECURE_NO_WARNINGS 

# Basic Obj directory
OUTPUT_DIR = ../bin/
LIB_DIR = ../bin/lib/

ifeq ($(OS),Windows_NT)
	OBJ_DIR = win/obj
	# extensions
	EXT_SHARED = .lib
	PRE_SHARED = 
	EXT_EXE = .exe
	SHARED = -fuse-ld=llvm-lib
	mkdir = mkdir $(subst /,\,$(1)) > nul 2>&1 || (exit 0)
	RM = del /Q /F /S $(subst /,\,$(1))
else
	OBJ_DIR = osx/obj
	# extensions
	EXT_SHARED = .so
	PRE_SHARED = lib
	EXT_EXE = 
	SHARED = -shared
	mkdir = mkdir -p $(1)
	RM = rm -rf $(1)
	
	UNAME_S := $(shell uname -s)
    ifeq ($(UNAME_S),Linux)
        # CCFLAGS += -D LINUX
    endif
    ifeq ($(UNAME_S),Darwin)
        # CCFLAGS += -D OSX
    endif
    UNAME_P := $(shell uname -p)
    ifeq ($(UNAME_P),x86_64)
        # CCFLAGS += -D AMD64
    endif
    ifneq ($(filter %86,$(UNAME_P)),)
        # CCFLAGS += -D IA32
    endif
    ifneq ($(filter arm%,$(UNAME_P)),)
        # CCFLAGS += -D ARM
    endif
endif

################
################ 

# Wren specific variables
INCLUDES_WREN = -I../src/wren
SRCS_WREN = $(wildcard ../src/wren/*.c) $(wildcard ../src/wren/*/*.c)
SRC_DIR_WREN = ../src/wren/
MAIN_WREN = wren
OBJS_WREN = $(SRCS_WREN:$(SRC_DIR_WREN)%.c=$(OBJ_DIR)/$(MAIN_WREN)/%.o)
DEP_WREN = $(OBJS_WREN:%.o=%.d)


INCLUDES_WREN_TEST = -I../src/test-wren
LIBS_WREN = -lwren
SRCS_WREN_TEST = $(wildcard ../src/test-wren/*.c) $(wildcard ../src/test-wren/*/*.c)
SRC_DIR_WREN_TEST = ../src/test-wren/
MAIN_WREN_TEST = wren_test
OBJS_WREN_TEST = $(SRCS_WREN_TEST:$(SRC_DIR_WREN_TEST)%.c=$(OBJ_DIR)/$(MAIN_WREN_TEST)/%.o)
DEP_WREN_TEST = $(OBJS_WREN_TEST:%.o=%.d)


INCLUDES_CRD = -I../src/cardinal
SRCS_CRD = $(wildcard ../src/cardinal/*.cpp) $(wildcard ../src/cardinal/*/*.cpp)
SRC_DIR_CRD = ../src/cardinal/
MAIN_CRD = cardinal
OBJS_CRD = $(SRCS_CRD:$(SRC_DIR_CRD)%.cpp=$(OBJ_DIR)/$(MAIN_CRD)/%.o)
DEP_CRD = $(OBJS_CRD:%.o=%.d)


INCLUDES_CRD_TEST = -I../src/test-cardinal
LIBS_CRD = -lcardinal
SRCS_CRD_TEST = $(wildcard ../src/test-cardinal/*.cpp)
SRC_DIR_CRD_TEST = ../src/test-cardinal/
MAIN_CRD_TEST = cardinal_test
OBJS_CRD_TEST = $(SRCS_CRD_TEST:$(SRC_DIR_CRD_TEST)%.cpp=$(OBJ_DIR)/$(MAIN_CRD_TEST)/%.o)
DEP_CRD_TEST = $(OBJS_CRD_TEST:%.o=%.d)

#
# The following part of the makefile is generic; it can be used to 
# build any executable just by changing the definitions above and by
# deleting dependencies appended to the file from 'make depend'
#

.PHONY: depend clean

all: $(MAIN_WREN) $(MAIN_WREN_TEST) $(MAIN_CRD) $(MAIN_CRD_TEST)

-include $(DEP_WREN)
-include $(DEP_WREN_TEST)
-include $(DEP_CRD)
-include $(DEP_CRD_TEST)

$(MAIN_WREN): $(OBJS_WREN) 
	$(call mkdir,$(LIB_DIR))
	$(CC) $(CFLAGS) $(SHARED) $(INCLUDES) $(INCLUDES_WREN) -o $(LIB_DIR)$(PRE_SHARED)$(MAIN_WREN)$(EXT_SHARED) $(OBJS_WREN) $(LFLAGS) $(DEFINES_EXPORT)

$(OBJS_WREN): $(OBJ_DIR)/$(MAIN_WREN)/%.o: $(SRC_DIR_WREN)%.c
	$(call mkdir,$(@D))
	$(CC) $(CFLAGS) -MMD $(INCLUDES) $(INCLUDES_WREN) -c $<  -o $@ $(DEFINES_EXPORT)


$(MAIN_WREN_TEST): $(OBJS_WREN_TEST) 
	$(call mkdir,$(OUTPUT_DIR))
	$(CC) $(CFLAGS) $(INCLUDES) $(INCLUDES_WREN_TEST) -o $(OUTPUT_DIR)$(MAIN_WREN_TEST)$(EXT_EXE) $(OBJS_WREN_TEST) $(LFLAGS) $(LIBS_WREN) $(DEFINES_IMPORT)

$(OBJS_WREN_TEST): $(OBJ_DIR)/$(MAIN_WREN_TEST)/%.o: $(SRC_DIR_WREN_TEST)%.c
	$(call mkdir,$(@D))
	$(CC) $(CFLAGS) -MMD $(INCLUDES) $(INCLUDES_WREN_TEST) -c $<  -o $@ $(DEFINES_IMPORT)




$(MAIN_CRD): $(OBJS_CRD) 
	$(call mkdir,$(LIB_DIR))
	$(CCPLUS) $(CPPFLAGS) $(SHARED) $(INCLUDES) $(INCLUDES_CRD) -o $(LIB_DIR)$(PRE_SHARED)$(MAIN_CRD)$(EXT_SHARED) $(OBJS_CRD) $(LFLAGS) $(DEFINES_EXPORT)

$(OBJS_CRD): $(OBJ_DIR)/$(MAIN_CRD)/%.o: $(SRC_DIR_CRD)%.cpp
	$(call mkdir,$(@D))
	$(CCPLUS) $(CPPFLAGS) -MMD $(INCLUDES) $(INCLUDES_CRD) -c $<  -o $@ $(DEFINES_EXPORT)

$(MAIN_CRD_TEST): $(OBJS_CRD_TEST) 
	$(call mkdir,$(OUTPUT_DIR))
	$(CCPLUS) $(CPPFLAGS) $(INCLUDES) $(INCLUDES_CRD_TEST) -o $(OUTPUT_DIR)$(MAIN_CRD_TEST)$(EXT_EXE) $(OBJS_CRD_TEST) $(LFLAGS) $(LIBS_CRD) $(DEFINES_IMPORT)

$(OBJS_CRD_TEST): $(OBJ_DIR)/$(MAIN_CRD_TEST)/%.o: $(SRC_DIR_CRD_TEST)%.cpp
	$(call mkdir,$(@D))
	$(CCPLUS) $(CPPFLAGS) -MMD $(INCLUDES) $(INCLUDES_CRD_TEST) -c $<  -o $@ $(DEFINES_IMPORT)


# $(RM) $(subst /,\,$(OBJ_DIR))\*.o
# $(RM) $(subst /,\,$(OBJ_DIR))\*.d
# $(RM) $(subst /,\,$(LIB_DIR))
# $(RM) $(subst /,\,$(OUTPUT_DIR))

clean:
	$(call RM,$(OBJ_DIR))
	$(call RM,$(LIB_DIR))
	$(call RM,$(OUTPUT_DIR))

# DO NOT DELETE THIS LINE -- make depend needs it