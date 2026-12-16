import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class ExportAudit extends GhidraScript {
    private static final long ENGINE_LO = 0x400000L, ENGINE_HI = 0x700000L;
    private static final String[] APIS = {"VirtualProtect","VirtualProtectEx","WriteProcessMemory","ReadProcessMemory",
        "WSASend","WSARecv","WSAStartup","sendto","recvfrom","connect","socket","closesocket","send","recv",
        "GetProcAddress","LoadLibrary","CreateFile","CreateFileMapping","MapViewOfFile",
        "SetWindowsHookEx","GetModuleHandle","CreateRemoteThread"};

    private boolean isApi(String n){
        if (n == null) return false;
        String ln = n.toLowerCase();
        for (String a : APIS) if (ln.equals(a.toLowerCase()) || ln.contains(a.toLowerCase())) return true;
        return false;
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        String out = args.length > 0 ? args[0] : "ghidra_functions.txt";
        PrintWriter pw = new PrintWriter(new BufferedWriter(new FileWriter(out)));
        DecompInterface di = new DecompInterface();
        di.setOptions(new DecompileOptions());
        di.openProgram(currentProgram);
        Listing listing = currentProgram.getListing();
        FunctionIterator fi = currentProgram.getFunctionManager().getFunctions(true);
        List<Function> patchers = new ArrayList<>();
        while (fi.hasNext()) {
            Function f = fi.next();
            if (f.isExternal() || f.isThunk()) continue;
            TreeSet<String> eng = new TreeSet<>();
            TreeSet<String> apis = new TreeSet<>();
            InstructionIterator ii = listing.getInstructions(f.getBody(), true);
            while (ii.hasNext()) {
                Instruction ins = ii.next();
                for (Reference r : ins.getReferencesFrom()) {
                    String rts = r.getReferenceType().toString();
                    boolean call = rts.contains("CALL") || ins.getFlowType().isCall();
                    boolean data = rts.contains("DATA") || rts.contains("READ") || rts.contains("WRITE");
                    if (!call && !data) continue;
                    Address to = r.getToAddress();
                    Function tf = getFunctionAt(to);
                    if (tf != null && tf.isExternal()) {
                        if (isApi(tf.getName())) apis.add(tf.getName());
                    } else if (tf == null) {
                        long v = to.getOffset();
                        if (v >= ENGINE_LO && v < ENGINE_HI) eng.add(String.format("%08X", v));
                    }
                }
            }
            StringBuilder sb = new StringBuilder();
            sb.append(String.format("%08X  %-44s size=%d", f.getEntryPoint().getOffset(), f.getName(), f.getBody().getNumAddresses()));
            if (!apis.isEmpty()) sb.append("  API:").append(apis);
            if (!eng.isEmpty())  sb.append("  ENGINE:").append(eng);
            pw.println(sb);
            if (!eng.isEmpty()) patchers.add(f);
        }
        pw.println();
        pw.println("===== DECOMPILED PATCHERS (functions referencing haloce.exe VA 0x00400000-0x006FFFFF) =====");
        int n = 0;
        for (Function f : patchers) {
            if (n >= 60) { pw.println("(capped at 60 functions)"); break; }
            n++;
            DecompileResults res = di.decompileFunction(f, 30, monitor);
            pw.println();
            pw.println("// ---- " + String.format("%08X", f.getEntryPoint().getOffset()) + "  " + f.getName() + " ----");
            if (res != null && res.getDecompiledFunction() != null)
                pw.println(res.getDecompiledFunction().getC());
            else
                pw.println("// decompile failed: " + (res != null ? res.getErrorMessage() : "null"));
        }
        di.dispose();
        pw.close();
        println("ExportAudit done, patchers=" + patchers.size());
    }
}
