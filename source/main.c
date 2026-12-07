#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>

static void boot_log(const char *stage)
{
    FILE *log;

    mkdir("/dev_hdd0/tmp", 0777);
    log = fopen("/dev_hdd0/tmp/PS3AI_BOOT.log", "a");
    if (!log)
        log = fopen("/dev_hdd0/game/PS3AI0001/USRDIR/PS3AI_BOOT.log", "a");
    if (log) {
        fprintf(log, "%s\n", stage);
        fflush(log);
        fclose(log);
    }
}

/*
 * Temporary startup diagnostic.
 * Deliberately does not initialize the bridge, pads, keyboard, mouse or RSX.
 * It stays alive for 30 seconds so startup can be checked independently.
 */
int main(int argc, const char *argv[])
{
    (void)argc;
    (void)argv;

    remove("/dev_hdd0/tmp/PS3AI_BOOT.log");
    remove("/dev_hdd0/game/PS3AI0001/USRDIR/PS3AI_BOOT.log");

    boot_log("MAIN_STARTED");
    sleep(10);
    boot_log("10_SECONDS");
    sleep(10);
    boot_log("20_SECONDS");
    sleep(10);
    boot_log("30_SECONDS_EXIT");
    return 0;
}
