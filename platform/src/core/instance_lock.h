// The single-instance lock's descriptor, for prefix snapshots: a
// single-threaded child keeps the parent's lock held and takes its own in
// the child's overlay.
#pragma once

#ifndef _WIN32
namespace platform::process {

// The descriptor of the held lock's file, or -1 where none is held.
int instance_lock_descriptor();
// The lock taken again in the current overlay, without releasing the
// parent's.
void move_instance_lock();
// The lock let go at an exit that skips the process's cleanup.
void release_instance_lock_for_exit();

} // namespace platform::process
#endif
