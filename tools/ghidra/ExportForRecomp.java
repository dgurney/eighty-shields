// Exports function boundaries and computed-jump targets as JSON for the
// static recompiler. Usage (headless post-script):
//   -postScript ExportForRecomp.java <output.json>
//@category Civ3Remaster

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;

import java.io.*;
import java.util.*;

public class ExportForRecomp extends GhidraScript {
	private static String hex(Address a) {
		return "\"0x" + Long.toHexString(a.getOffset()) + "\"";
	}

	private static String esc(String s) {
		StringBuilder b = new StringBuilder();
		for (char ch : s.toCharArray()) {
			if (ch == '"' || ch == '\\') b.append('\\');
			if (ch < 0x20) { b.append(String.format("\\u%04x", (int) ch)); continue; }
			b.append(ch);
		}
		return b.toString();
	}

	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		File out = new File(args[0]);
		Listing listing = currentProgram.getListing();
		try (PrintWriter w = new PrintWriter(new BufferedWriter(new FileWriter(out)))) {
			w.println("{");
			w.println("\"program\": \"" + esc(currentProgram.getName()) + "\",");

			w.println("\"functions\": [");
			boolean first = true;
			for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
				if (f.isExternal()) continue;
				if (!first) w.println(",");
				first = false;
				w.print("{\"entry\": " + hex(f.getEntryPoint()));
				w.print(", \"name\": \"" + esc(f.getName()) + "\"");
				w.print(", \"noreturn\": " + f.hasNoReturn() + "}");
			}
			w.println("\n],");

			// Computed jumps/calls whose targets Ghidra resolved (switch tables etc.)
			w.println("\"computed\": [");
			first = true;
			InstructionIterator it = listing.getInstructions(true);
			while (it.hasNext() && !monitor.isCancelled()) {
				Instruction ins = it.next();
				FlowType ft = ins.getFlowType();
				if (!ft.isComputed()) continue;
				List<String> targets = new ArrayList<>();
				for (Reference r : ins.getReferencesFrom()) {
					RefType rt = r.getReferenceType();
					if (rt.isFlow() && r.getToAddress().isMemoryAddress())
						targets.add(hex(r.getToAddress()));
				}
				if (!first) w.println(",");
				first = false;
				w.print("{\"at\": " + hex(ins.getAddress()) + ", \"kind\": \"" +
					(ft.isCall() ? "call" : "jump") + "\", \"targets\": [" +
					String.join(", ", targets) + "]}");
			}
			w.println("\n]");
			w.println("}");
		}
		println("wrote " + out);
	}
}
