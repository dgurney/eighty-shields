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
		FunctionManager functions = currentProgram.getFunctionManager();

		List<Function> selected = new ArrayList<>();
		if (args.length > 1) {
			for (String line : Files.readAllLines(Paths.get(args[1]))) {
				line = line.trim();
				if (line.isEmpty()) continue;
				Address address = toAddr(Long.parseLong(line.startsWith("0x") ? line.substring(2) : line, 16));
				if (functions.getFunctionAt(address) == null) {
					if (getInstructionAt(address) == null) disassemble(address);
					CreateFunctionCmd cmd = new CreateFunctionCmd(address);
					if (!cmd.applyTo(currentProgram, monitor))
						printerr("cannot create a function at " + address + ": " + cmd.getStatusMsg());
				}
				Function function = functions.getFunctionAt(address);
				if (function != null) selected.add(function);
			}
		}
		if (!only) {
			selected.clear();
			for (Function function : functions.getFunctions(true))
				if (!function.isExternal()) selected.add(function);
		}

		DecompInterface decompiler = new DecompInterface();
		decompiler.setOptions(new DecompileOptions());
		decompiler.toggleCCode(true);
		decompiler.toggleSyntaxTree(false);
		decompiler.setSimplificationStyle("decompile");
		decompiler.openProgram(currentProgram);
		int failed = 0;
		try (PrintWriter writer = new PrintWriter(new BufferedWriter(new FileWriter(out)))) {
			for (Function function : selected) {
				if (monitor.isCancelled()) break;
				DecompileResults result = decompiler.decompileFunction(function, 60, monitor);
				writer.println("// ==== " + function.getEntryPoint() + " " + function.getName() + " (" +
					function.getCallingConventionName() + ", purge " + function.getStackPurgeSize() + ")");
				if (result != null && result.decompileCompleted()) {
					writer.println(result.getDecompiledFunction().getC());
				} else {
					failed++;
					writer.println("// decompilation failed: " + (result == null ? "null" : result.getErrorMessage()));
				}
			}
		}
		decompiler.dispose();
		println("decompiled " + selected.size() + " functions (" + failed + " failed) -> " + out);
	}
}
