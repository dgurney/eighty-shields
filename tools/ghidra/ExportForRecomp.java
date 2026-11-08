// Exports function boundaries and computed-jump targets for the static
// recompiler (recomp trim-ghidra), a tab-separated record per line. Usage
// (headless post-script):
//   -postScript ExportForRecomp.java <output.tsv>
//@category Civ3Remaster

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;

import java.io.*;
import java.util.*;

public class ExportForRecomp extends GhidraScript {
	private static String hex(Address a) {
		return "0x" + Long.toHexString(a.getOffset());
	}

	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		File out = new File(args[0]);
		Listing listing = currentProgram.getListing();
		try (PrintWriter w = new PrintWriter(new BufferedWriter(new FileWriter(out)))) {
			w.println("program\t" + currentProgram.getName());
			for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
				if (f.isExternal()) continue;
				w.println("function\t" + hex(f.getEntryPoint()) + "\t" + f.getName() + "\t" + f.hasNoReturn());
			}

			// Computed jumps/calls whose targets Ghidra resolved (switch tables etc.)
			InstructionIterator it = listing.getInstructions(true);
			while (it.hasNext() && !monitor.isCancelled()) {
				Instruction ins = it.next();
				FlowType ft = ins.getFlowType();
				if (!ft.isComputed()) continue;
				StringBuilder line = new StringBuilder("computed\t" + hex(ins.getAddress()) + "\t" + (ft.isCall() ? "call" : "jump"));
				for (Reference r : ins.getReferencesFrom()) {
					RefType rt = r.getReferenceType();
					if (rt.isFlow() && r.getToAddress().isMemoryAddress())
						line.append("\t").append(hex(r.getToAddress()));
				}
				w.println(line);
			}
		}
		println("wrote " + out);
	}
}
