#include "client/platform/ios/DocumentPicker.hpp"

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <SDL3/SDL.h>
#include <utility>

@interface PerlinDocumentPicker : NSObject <UIDocumentPickerDelegate> {
@public
    perlin::ios::DocumentSelected done;
    std::function<void(int)> exported;
}
@end

@implementation PerlinDocumentPicker
- (void)documentPicker:(UIDocumentPickerViewController*)controller
    didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    if (exported) {
        auto finish = std::move(exported);
        finish(urls.count ? 1 : 0);
        return;
    }
    auto selected = std::move(done);
    NSURL* url = urls.firstObject;
    if (!selected || !url.isFileURL)
        return;
    const BOOL scoped = [url startAccessingSecurityScopedResource];
    if (const char* path = url.fileSystemRepresentation)
        selected(path);
    if (scoped)
        [url stopAccessingSecurityScopedResource];
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
    if (exported) {
        auto finish = std::move(exported);
        finish(0);
    }
    done = {};
}
@end

namespace perlin::ios {
    namespace {

        PerlinDocumentPicker* gDelegate = nil;

        UIViewController* TopController() {
            // SDL can own a legacy UIWindow without a connected UIWindowScene.
            int count = 0;
            SDL_Window** windows = SDL_GetWindows(&count);
            UIViewController* top = nil;
            for (int i = 0; i < count && !top; ++i) {
                void* handle = SDL_GetPointerProperty(SDL_GetWindowProperties(windows[i]),
                                                      SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
                UIWindow* window = (__bridge UIWindow*)handle;
                top = window.rootViewController;
            }
            SDL_free(windows);
            while (top.presentedViewController)
                top = top.presentedViewController;
            return top;
        }

        NSArray<UTType*>* TypesFor(const std::string& kind) {
            if (kind == "skin" || kind == "cape")
                return @[ UTTypePNG ];
            if (kind == "screenshot")
                return @[ UTTypePNG, UTTypeJPEG, UTTypeBMP ];
            if (kind == "replay_media")
                return @[ UTTypeImage, UTTypeMovie, UTTypeAudio ];

            return @[ UTTypeData, UTTypeZIP ];
        }
    }

    void ExportSkin(const std::string& name, const std::string& png, std::function<void(int)> done) {
        NSURL* temp = [NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES];
        NSURL* dir = [temp URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
        NSURL* file = [dir URLByAppendingPathComponent:[NSString stringWithUTF8String:name.c_str()]];
        NSData* data = [NSData dataWithBytes:png.data() length:png.size()];
        NSFileManager* manager = NSFileManager.defaultManager;
        if (![manager createDirectoryAtURL:dir
                withIntermediateDirectories:YES
                                 attributes:nil
                                      error:nullptr] ||
            ![data writeToURL:file atomically:YES]) {
            [manager removeItemAtURL:dir error:nullptr];
            done(-1);
            return;
        }
        UIViewController* top = TopController();
        if (!top || [top isKindOfClass:[UIDocumentPickerViewController class]]) {
            [manager removeItemAtURL:dir error:nullptr];
            done(-1);
            return;
        }
        UIDocumentPickerViewController* picker =
            [[UIDocumentPickerViewController alloc] initForExportingURLs:@[ file ] asCopy:YES];
        gDelegate = [PerlinDocumentPicker new];
        gDelegate->exported = [dir, done](int status) {
            [NSFileManager.defaultManager removeItemAtURL:dir error:nullptr];
            done(status);
        };
        picker.delegate = gDelegate;
        [top presentViewController:picker animated:YES completion:nil];
    }

    bool PickDocument(const std::string& kind, perlin::ios::DocumentSelected done) {
        const std::string k = kind;
        dispatch_async(dispatch_get_main_queue(), ^{
          UIViewController* top = TopController();
          if (!top || [top isKindOfClass:[UIDocumentPickerViewController class]])
              return;
          UIDocumentPickerViewController* picker =
              [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:TypesFor(k) asCopy:YES];
          picker.allowsMultipleSelection = NO;
          gDelegate = [PerlinDocumentPicker new];
          gDelegate->done = done;
          picker.delegate = gDelegate;
          [top presentViewController:picker animated:YES completion:nil];
        });
        return true;
    }
}
