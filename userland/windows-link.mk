# Parallel GCC LTO creates a nested Makefile that splits Windows paths at spaces.
# Keep both firmware slots buildable in a project folder with a French display name.
LDFLAGS += -flto=1
