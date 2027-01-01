#include <QGuiApplication>
#include <QPointF>
#include <QPointer>
#include <QQuickWindow>
#include <QRectF>
#include <QScreen>
#include <QVariant>
#import <UIKit/UIKit.h>

#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 260000
@interface OmaRPNHeaderGuideView : UIView {
    QPointer<QQuickWindow> _quickWindow;
}
- (instancetype)initWithQuickWindow:(QQuickWindow *)window;
@end

@implementation OmaRPNHeaderGuideView

- (instancetype)initWithQuickWindow:(QQuickWindow *)window {
    if ((self = [super initWithFrame:CGRectZero])) {
        _quickWindow = window;
        self.translatesAutoresizingMaskIntoConstraints = NO;
        self.userInteractionEnabled = NO;
        self.accessibilityElementsHidden = YES;
    }
    return self;
}

- (void)layoutSubviews {
    [super layoutSubviews];
    UIView *host = self.superview;
    const CGRect frame = self.frame;
    if (!_quickWindow || !host || CGRectIsEmpty(frame))
        return;
    // Qt Quick already avoids the regular safe area. Pass only the extra corner clearance.
    const CGRect safeFrame = host.safeAreaLayoutGuide.layoutFrame;
    const QPointF insets(qMax(0.0, CGRectGetMinX(frame) - CGRectGetMinX(safeFrame)),
                         qMax(0.0, CGRectGetMaxX(safeFrame) - CGRectGetMaxX(frame)));
    _quickWindow->setProperty("headerCornerInsets", insets);

#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 270100
    if (@available(iOS 27.1, *)) {
        QRectF controls;
        for (UIViewReservedRegion *region in [host reservedRegionsOfKind:UIViewReservedRegionKind.occlusionRegionKind]) {
            const CGRect bounds = region.frame;
            // Other occlusions, such as the resize handle, are outside the top bar.
            if (CGRectIsEmpty(bounds) || CGRectGetMidY(bounds) > CGRectGetMinY(safeFrame) + 44)
                continue;
            if (CGRectGetMaxX(bounds) <= CGRectGetMinX(frame) || CGRectGetMinX(bounds) >= CGRectGetMaxX(frame)) {
                controls = QRectF::fromCGRect(bounds).translated(-CGRectGetMinX(safeFrame), -CGRectGetMinY(safeFrame));
                break;
            }
        }
        _quickWindow->setProperty("headerWindowControls", controls);
    }
#endif
}

@end
#endif

namespace {

void watchFold(QQuickWindow *window) {
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 270100
    if (@available(iOS 27.1, *)) {
        // On iOS the Qt window's native handle is its UIView.
        UIView *view = reinterpret_cast<UIView *>(window->winId());
        const auto update = [window, view] {
            // Keep the split in place when the hinge moves from partly open to flat.
            UIViewReservedRegion *fold = [view
                reservedRegionsOfKind:UIViewReservedRegionKind.divisionRegionKind
                              options:UIViewReservedRegionQueryOptionsIncludeInactive].firstObject;
            QRectF frame;
            if (fold) {
                const CGRect bounds = fold.frame;
                frame = QRectF(bounds.origin.x, bounds.origin.y, bounds.size.width, bounds.size.height);
            }
            window->setProperty("displayFold", frame);
        };
        QObject::connect(window, &QQuickWindow::widthChanged, window, update, Qt::QueuedConnection);
        QObject::connect(window, &QQuickWindow::heightChanged, window, update, Qt::QueuedConnection);
        QObject::connect(window, &QQuickWindow::safeAreaMarginsChanged, window, update, Qt::QueuedConnection);
        const QPointer<QQuickWindow> target(window);
        UIHingeInteraction *interaction = [[UIHingeInteraction alloc] initWithUpdateHandler:
            ^(UIHingeInteraction *, UIHingeInteractionUpdate *) {
                if (target) QMetaObject::invokeMethod(target, update, Qt::QueuedConnection);
            }];
        [view addInteraction:interaction];
        [interaction release];
        update();
    }
#else
    Q_UNUSED(window);
#endif
}

void watchHeaderCorners(QQuickWindow *window) {
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 260000
    if (@available(iOS 26.0, *)) {
        UIView *view = reinterpret_cast<UIView *>(window->winId());
        if (view.traitCollection.userInterfaceIdiom != UIUserInterfaceIdiomPad)
            return;
        // UIKit updates the corner-adapted guide when the window controls appear or move.
        UILayoutGuide *guide = [view layoutGuideForLayoutRegion:[UIViewLayoutRegion
            marginsLayoutRegionWithCornerAdaptation:UIViewLayoutRegionAdaptivityAxisHorizontal]];
        auto *probe = [[OmaRPNHeaderGuideView alloc] initWithQuickWindow:window];
        [view addSubview:probe];
        [NSLayoutConstraint activateConstraints:@[
            [probe.leftAnchor constraintEqualToAnchor:guide.leftAnchor],
            [probe.rightAnchor constraintEqualToAnchor:guide.rightAnchor],
            [probe.topAnchor constraintEqualToAnchor:guide.topAnchor],
            [probe.heightAnchor constraintEqualToConstant:1]
        ]];
        [probe release];
    }
#else
    Q_UNUSED(window);
#endif
}

} // namespace

void showIosCalculator(QQuickWindow *window) {
    // On cold launch with the Duo open, Qt can report the outer display as
    // primary even after UIKit has attached the scene to the inner display.
    // Match the full screen dimensions, independent of the scene window size
    // and of whether UIKit and Qt have received the rotation yet.
    const auto screens = QGuiApplication::screens();
    if (screens.size() > 1) {
        for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
            if (scene.activationState != UISceneActivationStateForegroundActive ||
                ![scene isKindOfClass:UIWindowScene.class])
                continue;
            auto *windowScene = static_cast<UIWindowScene *>(scene);
            const CGSize bounds = windowScene.screen.bounds.size;
            const QSize size(qRound(bounds.width), qRound(bounds.height));
            for (QScreen *screen : screens) {
                const QSize geometry = screen->size();
                if (geometry == size || geometry.transposed() == size) {
                    window->setScreen(screen);
                    break;
                }
            }
            break;
        }
    }
    window->show();
    watchFold(window);
    watchHeaderCorners(window);
}
