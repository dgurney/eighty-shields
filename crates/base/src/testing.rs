//! Test support: a check that ends the process (`fatal`, which aborts) runs
//! in a child process of the test binary, and the parent reads what it
//! logged.

use std::process::Command;

const CHILD: &str = "CIV3_BASE_FATAL_CHILD";

/// Whether this process is the child that runs the test `name` (its path in
/// the crate, as the test harness names it).
pub fn is_child(name: &str) -> bool {
	std::env::var(CHILD).as_deref() == Ok(name)
}

/// Runs the test `name` again in a child process, which must end without
/// success, and gives what it wrote to stderr.
pub fn child_stderr(name: &str) -> String {
	let output = Command::new(std::env::current_exe().unwrap())
		.args(["--exact", name, "--nocapture", "--test-threads=1"])
		.env(CHILD, name)
		.output()
		.unwrap();
	assert!(!output.status.success(), "{name} did not end the process");
	String::from_utf8_lossy(&output.stderr).into_owned()
}

/// A test whose body must end the process with `fatal`, logging text that
/// contains `expected`.
macro_rules! fatal_test {
	($name:ident, $expected:expr, $body:block) => {
		#[test]
		#[allow(unreachable_code)]
		fn $name() {
			let path = concat!(module_path!(), "::", stringify!($name));
			let path = path.split_once("::").unwrap().1;
			if $crate::testing::is_child(path) {
				$body
				return;
			}
			let stderr = $crate::testing::child_stderr(path);
			assert!(
				stderr.contains($expected),
				"expected {:?} in the child's stderr: {stderr}",
				$expected
			);
		}
	};
}
pub(crate) use fatal_test;
