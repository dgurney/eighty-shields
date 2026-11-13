# A stand-in app with the bundle identifier of the iOS app,
# which Xcode builds only to register it with the team and make their
# provisioning profile (profile.sh). The real app is built with Ninja and
# signed by tools/bundle-ios.sh.
cmake_minimum_required(VERSION 3.28)
project(civ3remaster_profile LANGUAGES C)
add_executable(Civ3Remaster MACOSX_BUNDLE stub.c)
set_target_properties(Civ3Remaster PROPERTIES
	MACOSX_BUNDLE_GUI_IDENTIFIER "${BUNDLE_ID}"
	XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${BUNDLE_ID}"
	XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${TEAM}"
	XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
	XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "Apple Development"
	XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
