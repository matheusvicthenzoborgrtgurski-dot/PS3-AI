#include "plugin_storage.h"

#include <stdio.h>
#include <errno.h>
#include <sys/stat.h>

#define ROOT_DIR "/dev_hdd0/data/PS3-AI"
#define PLUGINS_DIR ROOT_DIR "/plugins"
#define CACHE_DIR ROOT_DIR "/cache"
#define LIBRARY_DIR ROOT_DIR "/library"

typedef struct {
    const char *id;
    const char *manifest;
} plugin_manifest;

static int ensure_directory(const char *path)
{
    if (mkdir(path, 0777) == 0) return 0;
    return errno == EEXIST ? 0 : -1;
}

static int write_if_missing(const char *path, const char *content)
{
    FILE *file = fopen(path, "r");
    if (file) {
        fclose(file);
        return 0;
    }
    file = fopen(path, "w");
    if (!file) return -1;
    if (fputs(content, file) < 0) {
        fclose(file);
        return -1;
    }
    return fclose(file) == 0 ? 0 : -1;
}

int plugin_storage_init(void)
{
    static const plugin_manifest manifests[] = {
        {
            "web_search",
            "{\n"
            "  \"schema_version\": 1,\n"
            "  \"id\": \"web_search\",\n"
            "  \"name\": \"Pesquisa na Web\",\n"
            "  \"version\": \"1.0.0\",\n"
            "  \"api\": 1,\n"
            "  \"kind\": \"bridge\",\n"
            "  \"entrypoint\": \"bridge:web_search\",\n"
            "  \"default_enabled\": true\n"
            "}\n"
        },
        {
            "github",
            "{\n"
            "  \"schema_version\": 1,\n"
            "  \"id\": \"github\",\n"
            "  \"name\": \"Pesquisa GitHub\",\n"
            "  \"version\": \"1.0.0\",\n"
            "  \"api\": 1,\n"
            "  \"kind\": \"bridge\",\n"
            "  \"entrypoint\": \"bridge:github\",\n"
            "  \"default_enabled\": true\n"
            "}\n"
        },
        {
            "brewology",
            "{\n"
            "  \"schema_version\": 1,\n"
            "  \"id\": \"brewology\",\n"
            "  \"name\": \"Catálogo Brewology\",\n"
            "  \"version\": \"1.0.0\",\n"
            "  \"api\": 1,\n"
            "  \"kind\": \"bridge\",\n"
            "  \"entrypoint\": \"bridge:brewology\",\n"
            "  \"default_enabled\": true\n"
            "}\n"
        },
        {
            "youtube_music",
            "{\n"
            "  \"schema_version\": 1,\n"
            "  \"id\": \"youtube_music\",\n"
            "  \"name\": \"YouTube Music\",\n"
            "  \"version\": \"0.12\",\n"
            "  \"api\": 1,\n"
            "  \"kind\": \"external\",\n"
            "  \"entrypoint\": null,\n"
            "  \"default_enabled\": false,\n"
            "  \"status\": \"adapter_required\"\n"
            "}\n"
        }
    };
    unsigned int i;
    char directory[256];
    char manifest_path[320];

    if (ensure_directory("/dev_hdd0/data") != 0 ||
        ensure_directory(ROOT_DIR) != 0 ||
        ensure_directory(PLUGINS_DIR) != 0 ||
        ensure_directory(CACHE_DIR) != 0 ||
        ensure_directory(LIBRARY_DIR) != 0)
        return -1;

    for (i = 0; i < sizeof(manifests) / sizeof(manifests[0]); ++i) {
        int n = snprintf(directory, sizeof(directory), "%s/%s",
                         PLUGINS_DIR, manifests[i].id);
        if (n <= 0 || (size_t)n >= sizeof(directory) ||
            ensure_directory(directory) != 0)
            return -2;
        n = snprintf(manifest_path, sizeof(manifest_path),
                     "%s/plugin.json", directory);
        if (n <= 0 || (size_t)n >= sizeof(manifest_path) ||
            write_if_missing(manifest_path, manifests[i].manifest) != 0)
            return -3;
    }
    return 0;
}
