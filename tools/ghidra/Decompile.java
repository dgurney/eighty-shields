// Writes Ghidra's decompilation to one C file, for reverse engineering.
// Usage (headless post-script, run with -readOnly):
//   -postScript Decompile.java <out.c> [entries.txt [only]]
// entries.txt lists extra function entry points (one hex address per line),
// e.g. vtable slots auto-analysis missed; they are created before
// decompiling. With "only", just those functions are written.
//@category EightyShields

import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;

import java.io.*;
import java.nio.file.*;
import java.util.*;

public class Decompile extends GhidraScript {
	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		File out = new File(args[0]);
		boolean only = args.length > 2 && args[2].equals("only");
		FunctionManager fm = currentProgram.getFunctionManager();

		List<Function> selected = new ArrayList<>();
		if (args.length > 1) {
			for (String l : Files.readAllLines(Paths.get(args[1]))) {
				l = l.trim();
				if (l.isEmpty()) continue;
				Address a = toAddr(Long.parseLong(l.startsWith("0x") ? l.substring(2) : l, 16));
				if (fm.getFunctionAt(a) == null) {
					if (getInstructionAt(a) == null) disassemble(a);
					CreateFunctionCmd cmd = new CreateFunctionCmd(a);
					if (!cmd.applyTo(currentProgram, monitor))
						printerr("cannot create a function at " + a + ": " + cmd.getStatusMsg());
				}
				Function f = fm.getFunctionAt(a);
				if (f != null) selected.add(f);
			}
		}
		if (!only) {
			selected.clear();
			for (Function f : fm.getFunctions(true))
				if (!f.isExternal()) selected.add(f);
		}

		DecompInterface ifc = new DecompInterface();
		ifc.setOptions(new DecompileOptions());
		ifc.toggleCCode(true);
		ifc.toggleSyntaxTree(false);
		ifc.setSimplificationStyle("decompile");
		ifc.openProgram(currentProgram);
		int failed = 0;
		try (PrintWriter w = new PrintWriter(new BufferedWriter(new FileWriter(out)))) {
			for (Function f : selected) {
				if (monitor.isCancelled()) break;
				DecompileResults res = ifc.decompileFunction(f, 60, monitor);
				w.println("// ==== " + f.getEntryPoint() + " " + f.getName() + " (" +
					f.getCallingConventionName() + ", purge " + f.getStackPurgeSize() + ")");
				if (res != null && res.decompileCompleted()) {
					w.println(res.getDecompiledFunction().getC());
				} else {
					failed++;
					w.println("// decompilation failed: " + (res == null ? "null" : res.getErrorMessage()));
				}
			}
		}
		ifc.dispose();
		println("decompiled " + selected.size() + " functions (" + failed + " failed) -> " + out);
	}
}
