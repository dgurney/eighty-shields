//! The recorder switches stacks at every instruction and enters Rust when a
//! batch fills. Keep guest integer flags, xmm and x87 values live across it.
use civ3_engine::dbt::{Engine, Mode, Stop, X87};
use civ3_engine::driver::{self, Layout};
use civ3_engine::results::TextSink;
use std::process::Command;

#[test]
fn instruction_trace() {
    // The DBT owns GS and the process signal handlers. Capture its real stderr
    // in a child, including the partial batch ending at the invalid instruction.
    if std::env::var_os("CIV3_TEST_TRACE_CHILD").is_none() {
        let output = Command::new(std::env::current_exe().unwrap())
            .args(["--exact", "instruction_trace", "--nocapture"])
            .env("CIV3_TEST_TRACE_CHILD", "1")
            .output().unwrap();
        let trace = String::from_utf8(output.stderr).unwrap();
        assert!(output.status.success(), "{}", trace.lines().last().unwrap_or(""));
        let lines: Vec<_> = trace.lines().collect();
        assert_eq!(lines.len(), 7 + 2 * 1024);
        assert!(lines[0].starts_with("  uc 30000000 (10) eax=00000000"));
        assert!(lines.last().unwrap().starts_with("  uc 30000019 (2) eax=deadbeef ecx=00000000 edx=deadbeef"));
        for (iteration, pair) in lines[4..4 + 2048].chunks_exact(2).enumerate() {
            let count = 1024 - iteration;
            assert!(pair[0].starts_with(&format!("  uc 30000011 (1) eax=deadbeef ecx={count:08x}")));
            assert!(pair[1].starts_with(&format!("  uc 30000012 (2) eax=deadbeef ecx={:08x}", count - 1)));
        }
        // Both full batches end on a conditional branch. DEC preserves carry
        // and DF. Only the final cld clears DF.
        for index in [1023, 2047] {
            assert!(lines[index].contains("30000012 (2)"));
            let flags = u32::from_str_radix(lines[index].split("efl=").nth(1).unwrap(), 16).unwrap();
            assert_eq!(flags & 0x441, 0x401);
        }
        assert!(lines.last().unwrap().ends_with("efl=00000247"));
        let panic = Command::new(std::env::current_exe().unwrap())
            .args(["--exact", "instruction_trace", "--nocapture"])
            .env("CIV3_TEST_TRACE_CHILD", "panic")
            .output().unwrap();
        assert_eq!(panic.status.code(), Some(73));
        assert_eq!(panic.stderr, trace.as_bytes());
        return;
    }
    driver::on_test_thread(|| {
        let code = [
            0x2e, 0x2e, 0x2e, 0x2e, 0x2e, 0xb8, 0xef, 0xbe, 0xad, 0xde, // mov eax, 0xdeadbeef (10 bytes)
            0x66, 0x0f, 0x6e, 0xc0, // movd xmm0, eax
            0xd9, 0xe8, // fld1
            0x90, // nop: the full batches now end just before jnz
            0x49, 0x75, 0xfd, // dec ecx; jnz to dec
            0xfc, // cld
            0x66, 0x0f, 0x7e, 0xc2, // movd edx, xmm0
            0x0f, 0x0b, // ud2
        ];
        let (code_fd, code_size) = driver::code_file(&code);
        let base = 0x3000_0000;
        driver::setup(Layout {
            code_base: base, code_fd, code_size, fs_base: 0,
            regions: Default::default(), image: Vec::new(), zones: None,
        }, Box::new(TextSink::new()));
        let gl = driver::g();
        if std::env::var_os("CIV3_TEST_TRACE_CHILD").as_deref() == Some(std::ffi::OsStr::new("panic")) {
            // End immediately after the recorder's hook. This also avoids a
            // core dump from unwinding through the assembly entry point.
            std::panic::set_hook(Box::new(|_| std::process::exit(73)));
            gl.engine.watch.sites.insert(base + 0x19);
            gl.engine.watch.hook = Box::new(|_, _| panic!("panic in a host helper"));
        }
        let x87 = X87 { tag: 0xffff, cw: 0x37f, ..Default::default() };
        gl.engine.entry_flags = 0x603; // DF and carry set
        let (regs, out) = Engine::run(Mode { print: true, ..Default::default() }, base,
            [0, 1024, 0, 0, 0, 0, 0, 0], &x87, 0x1f80, 3000, &mut *gl.folds);
        assert_eq!(gl.engine.stop, Stop::Interrupt(6));
        assert_eq!(regs[2], 0xdeadbeef);
        assert!(out.st.contains(&(1 << 63, 0x3fff)));
    });
}
