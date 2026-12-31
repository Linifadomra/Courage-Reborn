#include "cr/boot/assets/impl/asset_source_ios.hpp"

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "cr/boot/assets/setup.hpp"
#include "cr/core/config/config.hpp"
#include "cr/core/paths.hpp"
#include "cr/utility/log.hpp"

#include <string>

CR_FILENAME_LOGGER();

@interface CRIsoPickerDelegate : NSObject <UIDocumentPickerDelegate>
@property (nonatomic, copy) void (^finished)(NSURL *);
@end

@implementation CRIsoPickerDelegate
- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    self.finished(urls.firstObject);
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
    self.finished(nil);
}
@end

namespace {

UIViewController* topViewController() {
    UIWindow *win = nil;
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:[UIWindowScene class]]) continue;
        UIWindowScene *ws = (UIWindowScene *)scene;
        for (UIWindow *w in ws.windows) {
            if (w.isKeyWindow) { win = w; break; }
        }
        if (!win && ws.windows.count > 0) win = ws.windows.firstObject;
        if (win) break;
    }
    UIViewController *vc = win.rootViewController;
    while (vc.presentedViewController) vc = vc.presentedViewController;
    return vc;
}

CRIsoPickerDelegate *gPickerDelegate = nil;
NSURL *gPickedUrl = nil;

bool showIsoPicker() {
    NSArray<NSString *> *exts = @[@"iso", @"gcm", @"ciso", @"gcz", @"wia", @"rvz", @"wbfs"];
    NSMutableArray<UTType *> *types = [NSMutableArray array];
    for (NSString *ext in exts) {
        UTType *t = [UTType typeWithFilenameExtension:ext];
        if (t) [types addObject:t];
    }
    if (types.count == 0) [types addObject:[UTType typeWithIdentifier:@"public.data"]];

    UIDocumentPickerViewController *picker =
        [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types];
    picker.delegate = gPickerDelegate;
    picker.allowsMultipleSelection = NO;

    UIViewController *root = topViewController();
    if (!root) return false;
    [root presentViewController:picker animated:YES completion:nil];
    return true;
}

}

namespace cr::boot::assets::impl {

    bool pickDiscImage(std::function<void(const char *path)> done) {
        gPickerDelegate = [[CRIsoPickerDelegate alloc] init];
        gPickerDelegate.finished = ^(NSURL *url) {
            if (url) {
                [gPickedUrl stopAccessingSecurityScopedResource];
                gPickedUrl = [url startAccessingSecurityScopedResource] ? url : nil;
            }
            done(url.path.UTF8String);
        };
        if (showIsoPicker()) {
            return true;
        }
        done(nullptr);
        return false;
    }

    void releaseDiscImage(const std::string &) {
        [gPickedUrl stopAccessingSecurityScopedResource];
        gPickedUrl = nil;
    }
}

namespace cr::boot::assets::impl {

    AssetSourceIOS::AssetSourceIOS(cr::platform::IPlatform& platform)
        : mPlatform(platform) {}

    AssetSourceIOS::~AssetSourceIOS() {
        releaseDiscImage({});
    }

    bool AssetSourceIOS::EnsureDataDirectory() {
        Config::paths.data_path.value = Paths::GetWriteDir();
        Paths::EnsureDirectory(Paths::GetUserDir());
        Config::WriteConfig();
        return true;
    }

    bool AssetSourceIOS::AcquireDiscImage(std::string& outPath) {
        if (!mPlatform.InitVideo()) {
            return false;
        }

        mPlatform.ShowSimpleMessageBox(
            cr::platform::IPlatform::MessageBoxFlags::MSG_INFORMATION,
            GAME_TITLE,
            "Game assets not found.\n\n"
            "Please select your Twilight Princess GameCube disc file.",
            nullptr);

        while (true) {
            std::string selected;
            bool done = false;
            std::string *result = &selected;
            pickDiscImage([&done, result](const char *path) {
                if (path) *result = path;
                done = true;
            });
            while (!done) {
                [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                         beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
            }
            if (selected.empty()) {
                LOG_INFO("User cancelled file selection.");
                return false;
            }

            if (!selected.empty() && cr::boot::assets::IsValidDiscImage(selected.c_str())) {
                LOG_INFO("Selected ISO: {}", selected);
                outPath = selected;
                return true;
            }

            releaseDiscImage(selected);
            mPlatform.ShowSimpleMessageBox(
                cr::platform::IPlatform::MessageBoxFlags::MSG_ERROR,
                "Invalid ISO",
                "Not a recognized Twilight Princess disc image.\n"
                "Wii discs are not supported yet.\n"
                "Supported formats: ISO, GCM, CISO, GCZ, WIA, RVZ, WBFS\n\n"
                "Please select the correct file.",
                nullptr);
        }
    }
}
