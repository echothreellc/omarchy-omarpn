#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface WatchCalculator : NSObject
@property(nonatomic, readonly) NSDictionary<NSString *, id> *snapshot;
- (void)pressKey:(NSString *)key NS_SWIFT_NAME(press(_:));
- (void)duplicateLevel:(NSInteger)level NS_SWIFT_NAME(duplicate(_:));
@end

NS_ASSUME_NONNULL_END
