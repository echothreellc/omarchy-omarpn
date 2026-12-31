#import "WatchCalculator.h"

#include "backend.h"
#include <memory>

@implementation WatchCalculator {
    std::unique_ptr<Backend> _backend;
}

- (instancetype)init {
    if (self = [super init]) _backend = std::make_unique<Backend>();
    return self;
}

- (NSDictionary<NSString *, id> *)snapshot {
    const auto display = _backend->display();
    const auto rows = display.value("rows").toStringList();
    const auto depth = display.value("depth").toInt();
    NSMutableArray<NSString *> *stack = [NSMutableArray arrayWithCapacity:depth];
    for (int index = depth - 1; index >= 0; --index)
        [stack addObject:rows.at(index).toNSString()];
    return @{
        @"stack": stack,
        @"entry": display.value("editing").toBool() ? rows.constLast().toNSString() : @"",
        @"error": display.value("error").toString().toNSString(),
        @"shift": display.value("shift").toString().toNSString(),
        @"canUndo": @(display.value("canUndo").toBool())
    };
}

- (void)pressKey:(NSString *)key {
    const auto action = QString::fromNSString(key);
    // ENTER remains the primary entry and duplication key on the watch.
    if (action == "enter") {
        const auto shift = _backend->display().value("shift").toString();
        if (!shift.isEmpty()) _backend->press(shift);
    }
    _backend->press(action);
}

- (void)duplicateLevel:(NSInteger)level {
    if (level >= 1 && level <= 100)
        _backend->changeLevel(Backend::StackAction::Pick, int(level));
}

@end
