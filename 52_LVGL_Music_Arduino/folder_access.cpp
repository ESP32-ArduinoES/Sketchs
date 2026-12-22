#include "folder_access.h"
#include "SD_MMC.h"

std::list<FolderEntry> folder_list(const char *path)
{
    std::list<FolderEntry> entries;
    File directory = SD_MMC.open(path);

    if (!directory || !directory.isDirectory()) {
        return entries;
    }

    File file = directory.openNextFile();
    while (file) {
        FolderEntry entry;
        entry.name = file.name();
        entry.is_directory = file.isDirectory();
        entry.size = entry.is_directory ? 0 : file.size();
        entries.push_back(entry);
        file.close();
        file = directory.openNextFile();
    }

    directory.close();
    return entries;
}

bool folder_exists(const char *path)
{
    return SD_MMC.exists(path);
}

bool folder_create(const char *path)
{
    if (SD_MMC.exists(path)) {
        return true;
    }
    return SD_MMC.mkdir(path);
}
