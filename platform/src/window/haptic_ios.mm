#include "haptic_ios.h"

#import <UIKit/UIKit.h>

namespace platform::haptic {

void long_press() {
	// Main thread, as UIKit wants: touch input is handled where SDL's events are.
	static UIImpactFeedbackGenerator* g = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleMedium];
	[g impactOccurred];
}

} // namespace platform::haptic
