#import <TargetConditionals.h>
#if TARGET_OS_IOS && !TARGET_OS_MACCATALYST
#import "ios_native.hpp"
#import <objc/runtime.h>

// UIKit holds a weak delegate. Keep it with the progress instance, not with
// the C++ model, which may have left scope by the first time the page moves.
@interface LGPageProgressDelegate : NSObject <UIPageControlTimerProgressDelegate> {
@public
    lg::ios::PageControlProgress callbacks;
}
@end

@implementation LGPageProgressDelegate
- (float)pageControlProgress:(UIPageControlProgress*)progress initialProgressForPage:(NSInteger)page {
    auto& initial=callbacks.initialProgressForPage;
    return initial ? lg::clampf(initial(int(page)),0,1) : 0;
}
- (void)pageControlProgressVisibilityDidChange:(UIPageControlProgress*)progress {
    if (auto handler=callbacks.onVisibilityChange) handler(progress.isProgressVisible);
}
- (void)pageControlTimerProgressDidChange:(UIPageControlTimerProgress*)progress {
    if (auto handler=callbacks.onTimerChange) handler();
}
- (BOOL)pageControlTimerProgress:(UIPageControlTimerProgress*)progress shouldAdvanceToPage:(NSInteger)page {
    auto& allow=callbacks.shouldAdvanceToPage;
    return !allow || allow(int(page));
}
@end

namespace lg::ios::native {
UIPageControlProgress* pageProgress(const PageControlProgress& progress) {
    UIPageControlProgress* result;
    if (progress.preferredDuration>0 || !progress.durations().empty()) {
        auto timer=[[UIPageControlTimerProgress alloc] initWithPreferredDuration:
                    progress.preferredDuration>0 ? progress.preferredDuration : 1.0];
        timer.resetsToInitialPageAfterEnd=progress.resetsToInitialPageAfterEnd;
        for (auto& [page,seconds] : progress.durations()) [timer setDuration:seconds forPage:page];
        result=timer;
    } else result=[UIPageControlProgress new];
    auto delegate=[LGPageProgressDelegate new];
    delegate->callbacks=progress;
    static char key;
    objc_setAssociatedObject(result,&key,delegate,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    result.delegate=delegate;
    result.currentProgress=clampf(progress.currentProgress,0,1);
    return result;
}
} // namespace lg::ios::native
#endif
