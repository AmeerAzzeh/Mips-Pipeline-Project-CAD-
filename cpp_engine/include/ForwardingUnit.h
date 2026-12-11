// Forwarding (bypassing) unit. Compares the source registers of the
// instruction in EX with the destination registers held in the EX/MA and
// MA/WR pipeline registers and selects the newest valid value.
#pragma once
#include <cstdint>
#include <string>

#include "PipelineRegister.h"

namespace mips {

enum class ForwardSource { None, EX_MA, MA_WR };

struct ForwardDecision {
    ForwardSource source = ForwardSource::None;
    int32_t value = 0;
    int producerDyn = -1;
    int producerIdx = -1;
    // Classic mux control encoding (ForwardA / ForwardB):
    //   00 = value read from the register file in RR
    //   10 = EX/MA pipeline register (textbook EX/MEM)
    //   01 = MA/WR pipeline register (textbook MEM/WB)
    std::string signal() const {
        return source == ForwardSource::EX_MA ? "10" : source == ForwardSource::MA_WR ? "01" : "00";
    }
    std::string path() const {
        return source == ForwardSource::EX_MA ? "EX/MA → EX"
             : source == ForwardSource::MA_WR ? "MA/WR → EX" : "";
    }
};

class ForwardingUnit {
public:
    // EX/MA has priority because it holds the most recent (younger) producer.
    // A load in EX/MA has no value yet (it is read in MA) and is never forwarded
    // from there; the hazard detection unit guarantees this never occurs.
    ForwardDecision resolve(int reg, const EX_MA& exma, const MA_WR& mawr) const {
        ForwardDecision d;
        if (reg == 0) return d;
        if (exma.valid && exma.dest == reg && !exma.isLoad) {
            d.source = ForwardSource::EX_MA;
            d.value = exma.aluResult;
            d.producerDyn = exma.dyn;
            d.producerIdx = exma.idx;
        } else if (mawr.valid && mawr.dest == reg) {
            d.source = ForwardSource::MA_WR;
            d.value = mawr.value;
            d.producerDyn = mawr.dyn;
            d.producerIdx = mawr.idx;
        }
        return d;
    }
};

}  // namespace mips
