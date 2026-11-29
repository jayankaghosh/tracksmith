#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <MediaPlayer/MediaPlayer.h>
#import <AVFoundation/AVFoundation.h>
#include "PickersIOS.h"

namespace
{
    juce::String toJuce (NSString* s)          { return juce::String::fromUTF8 (s != nil ? [s UTF8String] : ""); }
    NSString* toNS (const juce::String& s)     { return [NSString stringWithUTF8String: s.toRawUTF8()]; }
}

using ts::ios::PickedSong;

namespace
{
    UIViewController* topController()
    {
        UIWindow* window = nil;

        for (UIScene* scene in [UIApplication sharedApplication].connectedScenes)
            if ([scene isKindOfClass: [UIWindowScene class]])
                for (UIWindow* w in ((UIWindowScene*) scene).windows)
                    if (w.isKeyWindow)
                        window = w;

        auto* vc = window.rootViewController;

        while (vc.presentedViewController != nil)
            vc = vc.presentedViewController;

        return vc;
    }

    /** Picked files land here and are removed once a song has been made from them. */
    juce::File inbox()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Picked");
        dir.createDirectory();
        return dir;
    }

    void finish (std::function<void (PickedSong)> done, PickedSong song)
    {
        juce::MessageManager::callAsync ([done, song] { done (song); });
    }
}

// Delegates live as long as their picker: each holds itself until it reports.
@interface TSFilesDelegate : NSObject<UIDocumentPickerDelegate>
@property (nonatomic, assign) std::function<void (PickedSong)>* done;
@end

@implementation TSFilesDelegate
- (void) documentPicker: (UIDocumentPickerViewController*) picker didPickDocumentsAtURLs: (NSArray<NSURL*>*) urls
{
    PickedSong song;

    if (NSURL* url = urls.firstObject)
    {
        // Opened as a copy: the file is already the app's own, in its temporary folder.
        auto from = juce::File (toJuce (url.path));
        auto to = inbox().getNonexistentChildFile (from.getFileNameWithoutExtension(), from.getFileExtension());

        if (from.moveFileTo (to) || from.copyFileTo (to))
            song.file = to;
        else
            song.problem = "That file couldn't be read.";
    }

    finish (*_done, song);
    delete _done;
    [self release];
}

- (void) documentPickerWasCancelled: (UIDocumentPickerViewController*) picker
{
    finish (*_done, {});
    delete _done;
    [self release];
}
@end

@interface TSMusicDelegate : NSObject<MPMediaPickerControllerDelegate>
@property (nonatomic, assign) std::function<void (PickedSong)>* done;
@end

@implementation TSMusicDelegate
- (void) mediaPicker: (MPMediaPickerController*) picker didPickMediaItems: (MPMediaItemCollection*) collection
{
    [picker dismissViewControllerAnimated: YES completion: nil];
    auto* item = collection.items.firstObject;
    auto done = *_done;
    delete _done;
    [self release];

    PickedSong song;
    song.title = toJuce (item.title ?: @"");
    song.artist = toJuce (item.artist ?: @"");
    NSURL* asset = item.assetURL;

    if (asset == nil || item.hasProtectedAsset)
    {
        song.problem = "iOS doesn't let apps read that song (Apple Music or not downloaded). Use a song file from Files instead.";
        finish (done, song);
        return;
    }

    // Exported to an M4A without re-encoding where possible.
    auto out = inbox().getNonexistentChildFile (song.title.isNotEmpty() ? juce::File::createLegalFileName (song.title) : juce::String ("Song"), ".m4a");
    auto* export_ = [[AVAssetExportSession alloc] initWithAsset: [AVURLAsset URLAssetWithURL: asset options: nil]
                                                     presetName: AVAssetExportPresetAppleM4A];
    export_.outputURL = [NSURL fileURLWithPath: toNS (out.getFullPathName())];
    export_.outputFileType = AVFileTypeAppleM4A;

    [export_ exportAsynchronouslyWithCompletionHandler: ^
    {
        auto result = song;

        if (export_.status == AVAssetExportSessionStatusCompleted)
            result.file = out;
        else
            result.problem = "That song couldn't be read from the library.";

        [export_ release];
        finish (done, result);
    }];
}

- (void) mediaPickerDidCancel: (MPMediaPickerController*) picker
{
    [picker dismissViewControllerAnimated: YES completion: nil];
    finish (*_done, {});
    delete _done;
    [self release];
}
@end

namespace ts::ios
{
void pickSongFromFiles (std::function<void (PickedSong)> done)
{
    auto* picker = [[[UIDocumentPickerViewController alloc] initForOpeningContentTypes: @[ UTTypeAudio ] asCopy: YES] autorelease];
    auto* delegate = [[TSFilesDelegate alloc] init];
    delegate.done = new std::function<void (PickedSong)> (std::move (done));
    picker.delegate = delegate;
    picker.allowsMultipleSelection = NO;
    [topController() presentViewController: picker animated: YES completion: nil];
}

void pickSongFromMusicLibrary (std::function<void (PickedSong)> done)
{
    auto present = [done]
    {
        auto* picker = [[[MPMediaPickerController alloc] initWithMediaTypes: MPMediaTypeMusic] autorelease];
        auto* delegate = [[TSMusicDelegate alloc] init];
        delegate.done = new std::function<void (PickedSong)> (done);
        picker.delegate = delegate;
        picker.allowsPickingMultipleItems = NO;
        picker.showsCloudItems = NO;
        picker.prompt = @"Choose a song to sing";
        [topController() presentViewController: picker animated: YES completion: nil];
    };

    [MPMediaLibrary requestAuthorization: ^(MPMediaLibraryAuthorizationStatus status)
    {
        juce::MessageManager::callAsync ([present, done, status]
        {
            if (status == MPMediaLibraryAuthorizationStatusAuthorized)
                present();
            else
                done ({ {}, {}, {}, "Allow Tracksmith to use your music library in Settings > Privacy & Security > Media & Apple Music." });
        });
    }];
}

void shareFile (const juce::File& file)
{
    auto* url = [NSURL fileURLWithPath: toNS (file.getFullPathName())];
    auto* sheet = [[[UIActivityViewController alloc] initWithActivityItems: @[ url ] applicationActivities: nil] autorelease];
    auto* top = topController();
    sheet.popoverPresentationController.sourceView = top.view;
    [top presentViewController: sheet animated: YES completion: nil];
}

void keepScreenOn (bool on)
{
    [UIApplication sharedApplication].idleTimerDisabled = on;
}
}
