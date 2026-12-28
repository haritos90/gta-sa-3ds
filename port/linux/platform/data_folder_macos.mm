// macOS: the data folder chosen at first start (#4673, docs/macos-port.md#folders). A .app started from the Finder (or
// `open`) starts in / with no arguments, so when neither the remembered folder nor the .app's own folder is the game's,
// paths.cpp asks here: a folder chooser (NSOpenPanel) until the player picks a folder with models/gta3.img and
// data/gta.dat, or cancels. Before SDL starts, so this makes the application's NSApp itself.
//
// Tests: $GTASA_PORT_DATA_CHOOSE stands for the player's pick (no panel), and $GTASA_PORT_NO_MESSAGE_BOX shows none
// (CI: the data-folder message and exit 1, as before).
#import <AppKit/AppKit.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>
#include "portlog.h"  // PortLog: the ports' log, written by its own thread (#5733)

namespace {

bool HasGame(const std::string &folder)
{
    return access((folder + "/models/gta3.img").c_str(), R_OK) == 0 &&
           access((folder + "/data/gta.dat").c_str(), R_OK) == 0;
}

}  // namespace

// The folder the player chose, or "" if they cancelled (or no panel can be shown)
std::string PortChooseDataFolder()
{
    if (const char *test = getenv("GTASA_PORT_DATA_CHOOSE"))
        return test;
    if (getenv("GTASA_PORT_NO_MESSAGE_BOX"))
        return std::string();
    std::string chosen;
    @autoreleasepool
    {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp activateIgnoringOtherApps:YES];
        NSString *message = @"Choose the folder of your copy of GTA: San Andreas for PC (the one with the models and "
                            @"data folders).";
        while (true)
        {
            NSOpenPanel *panel = [NSOpenPanel openPanel];
            panel.canChooseDirectories = YES;
            panel.canChooseFiles = NO;
            panel.allowsMultipleSelection = NO;
            panel.canCreateDirectories = NO;
            panel.title = @"GTA: San Andreas";
            panel.message = message;
            panel.prompt = @"Choose";
            if ([panel runModal] != NSModalResponseOK || panel.URLs.count == 0)
                break;
            const char *path = panel.URLs[0].fileSystemRepresentation;
            if (path && HasGame(path))
            {
                chosen = path;
                break;
            }
            message = [NSString stringWithFormat:@"%s isn't the game's folder: it has no models/gta3.img or "
                                                 @"data/gta.dat. Choose the folder of your copy of GTA: San Andreas "
                                                 @"for PC.",
                                                 path ? path : "That"];
        }
    }
    PortLogInfo("gta_sa: data folder chooser: %s\n", chosen.empty() ? "cancelled" : chosen.c_str());
    return chosen;
}
