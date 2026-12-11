// Command-line front end of the simulation engine.
//
//   mips_engine simulate  < request.txt   -> JSON result on stdout
//   mips_engine validate  < request.txt   -> JSON diagnostics on stdout
//   mips_engine version
//
// Request format (plain text, produced by backend/simulator_service.py):
//   CONFIG forwarding=1 reorder=0 split=0 mem=1024 maxcycles=2000
//   REG <regIndex> <value>          (any number of lines)
//   MEM <byteAddress> <value>       (any number of lines)
//   CODE
//   <MIPS assembly until end of input>
#include <algorithm>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>

#include "PipelineCPU.h"

using namespace mips;

static long long toLL(const std::string& s, long long def) {
    try { return std::stoll(s, nullptr, 0); } catch (...) { return def; }
}

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    std::string cmd = argc > 1 ? argv[1] : "simulate";
    if (cmd == "version") {
        std::cout << "{\"engine\":\"mips-pipeline-engine\",\"version\":\"1.0.0\"}\n";
        return 0;
    }
    std::string input((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
    SimConfig cfg;
    InitialState init;
    std::string code;
    std::istringstream in(input);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "CODE") {
            code.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            break;
        }
        std::istringstream ls(line);
        std::string kind;
        ls >> kind;
        if (kind == "CONFIG") {
            std::string kv;
            while (ls >> kv) {
                auto eq = kv.find('=');
                if (eq == std::string::npos) continue;
                std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
                if (k == "forwarding") cfg.forwarding = v == "1";
                else if (k == "reorder") cfg.reorder = v == "1";
                else if (k == "split") cfg.splitRegisterFile = v == "1";
                else if (k == "mem") cfg.memBytes = static_cast<uint32_t>(std::max(64LL, std::min(65536LL, toLL(v, 1024))));
                else if (k == "maxcycles") cfg.maxCycles = static_cast<int>(std::max(10LL, std::min(20000LL, toLL(v, 2000))));
            }
        } else if (kind == "REG") {
            std::string r, v;
            ls >> r >> v;
            long long ri = toLL(r, -1);
            if (ri > 0 && ri < 32) init.regs.push_back({static_cast<int>(ri), static_cast<int32_t>(toLL(v, 0))});
        } else if (kind == "MEM") {
            std::string a, v;
            ls >> a >> v;
            long long ai = toLL(a, -1);
            if (ai >= 0) init.mem.push_back({static_cast<uint32_t>(ai), static_cast<int32_t>(toLL(v, 0))});
        }
    }
    Json out = cmd == "validate" ? validateSource(code, cfg.splitRegisterFile) : runEngine(code, cfg, init);
    std::cout << out.dump() << "\n";
    return 0;
}
