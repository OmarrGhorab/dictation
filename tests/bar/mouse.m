// Moves the mouse and finds the bar for bar_test.py, because Python can't do that on a Mac.
// Usage: mouse move|down|drag|up X Y, mouse screen, mouse bar PID
#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 2) return 2;
        NSString *what = @(argv[1]);
        if ([what isEqualToString:@"screen"]) {
            CGRect all = CGDisplayBounds(CGMainDisplayID());
            printf("%d %d\n", (int)all.size.width, (int)all.size.height);
            return 0;
        }
        if ([what isEqualToString:@"bar"] && argc > 2) {
            // Window titles are a secret here, so the bar is the app's one large window that is above ordinary ones.
            NSArray *all = CFBridgingRelease(CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID));
            for (NSDictionary *one in all) {
                CGRect box = CGRectZero;
                CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)one[(id)kCGWindowBounds], &box);
                if ([one[(id)kCGWindowOwnerPID] intValue] != atoi(argv[2]) || [one[(id)kCGWindowLayer] intValue] <= 0 || box.size.width < 1000) continue;
                printf("%d %d\n", (int)CGRectGetMidX(box), (int)CGRectGetMidY(box));
                break;
            }
            return 0;
        }
        if (argc < 4) return 2;
        CGEventType type = [what isEqualToString:@"down"] ? kCGEventLeftMouseDown : [what isEqualToString:@"up"] ? kCGEventLeftMouseUp : [what isEqualToString:@"drag"] ? kCGEventLeftMouseDragged : kCGEventMouseMoved;
        CGEventRef e = CGEventCreateMouseEvent(NULL, type, CGPointMake(atoi(argv[2]), atoi(argv[3])), kCGMouseButtonLeft);
        CGEventPost(kCGHIDEventTap, e);
        CFRelease(e);
        usleep(10000); // or it is over before the event is on its way
        return 0;
    }
}
