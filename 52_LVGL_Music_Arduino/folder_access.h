#pragma once

#include <Arduino.h>
#include <list>

struct FolderEntry {
    String name;
    bool is_directory;
    size_t size;
};

std::list<FolderEntry> folder_list(const char *path);
bool folder_exists(const char *path);
bool folder_create(const char *path);
