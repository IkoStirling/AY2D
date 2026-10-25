#include <AY2D/FacilityLogic2D.h>
#include <AY2D/FacilityNetwork2D.h>

#include <cstdint>
#include <iostream>

using namespace ayt::ay2d;

int main() {
    FacilityLogicNetwork2D control;
    FacilityNetwork2D resources;
    if (control.initialize(3, 1) != FacilityLogicError2D::None
        || resources.initialize(2, 1) != FacilityError2D::None)
        return 1;

    FacilityLogicNode2D switchNode;
    switchNode.id = 1; switchNode.cell = {0, 0};
    switchNode.gate = FacilityLogicGate2D::Source;
    switchNode.outputPorts = 2; // East.
    FacilityLogicNode2D wire;
    wire.id = 2; wire.cell = {1, 0};
    wire.gate = FacilityLogicGate2D::Relay;
    wire.inputPorts = 8; wire.outputPorts = 2;
    FacilityLogicNode2D controlOutput;
    controlOutput.id = 3; controlOutput.cell = {2, 0};
    controlOutput.gate = FacilityLogicGate2D::Relay;
    controlOutput.inputPorts = 8;
    if (control.upsert(switchNode) != FacilityLogicError2D::None
        || control.upsert(wire) != FacilityLogicError2D::None
        || control.upsert(controlOutput) != FacilityLogicError2D::None)
        return 2;

    FacilityNode2D generator;
    generator.id = 10; generator.cell = {0, 0};
    generator.resource = 1; generator.ports = 2;
    FacilityNode2D consumer;
    consumer.id = 20; consumer.cell = {1, 0};
    consumer.resource = 1; consumer.ports = 8; consumer.demand = 5;
    if (resources.upsert(generator) != FacilityError2D::None
        || resources.upsert(consumer) != FacilityError2D::None
        || control.setSource(1, true) != FacilityLogicError2D::None)
        return 3;

    // The game owns this binding: a control output enables production.
    for (std::uint64_t tick = 1; tick <= 4; ++tick) {
        const auto signals = control.step(tick);
        generator.production = control.output(3) ? 5 : 0;
        if (resources.upsert(generator) != FacilityError2D::None) return 4;
        const auto supply = resources.step(tick);
        if (signals.error != FacilityLogicError2D::None
            || supply.error != FacilityError2D::None) return 5;
        const auto expected = tick >= 3 ? 5u : 0u;
        if (supply.delivered != expected) return 6;
        std::cout << "tick " << tick << ": control="
            << control.output(3) << " delivered=" << supply.delivered
            << " unmet=" << supply.nodes[1].unmet << '\n';
    }
    return 0;
}
