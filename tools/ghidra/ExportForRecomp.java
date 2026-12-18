// Exports function boundaries and computed-jump targets as a tab-separated
// record per line. Usage (headless post-script):
//   -postScript ExportForRecomp.java <output.tsv>
//@category EightyShields

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;

import java.io.*;
import java.util.*;

public class ExportForRecomp extends GhidraScript {
	private static String hex(Address address) {
		return "0x" + Long.toHexString(address.getOffset());
	}

	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		File out = new File(args[0]);
		Listing listing = currentProgram.getListing();
		try (PrintWriter writer = new PrintWriter(new BufferedWriter(new FileWriter(out)))) {
			writer.println("program\t" + currentProgram.getName());
			for (Function function : currentProgram.getFunctionManager().getFunctions(true)) {
				if (function.isExternal()) continue;
				writer.println("function\t" + hex(function.getEntryPoint()) + "\t" + function.getName() + "\t" + function.hasNoReturn());
			}

			// Computed jumps/calls whose targets Ghidra resolved (switch tables etc.)
			InstructionIterator instructions = listing.getInstructions(true);
			while (instructions.hasNext() && !monitor.isCancelled()) {
				Instruction instruction = instructions.next();
				FlowType flow = instruction.getFlowType();
				if (!flow.isComputed()) continue;
				StringBuilder line = new StringBuilder("computed\t" + hex(instruction.getAddress()) + "\t" + (flow.isCall() ? "call" : "jump"));
				for (Reference reference : instruction.getReferencesFrom()) {
					RefType referenceType = reference.getReferenceType();
					if (referenceType.isFlow() && reference.getToAddress().isMemoryAddress())
						line.append("\t").append(hex(reference.getToAddress()));
				}
				writer.println(line);
			}
		}
		println("wrote " + out);
	}
}
