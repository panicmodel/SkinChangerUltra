#pragma once

namespace skinchanger {
enum class ApplyGate { Ready, BridgeUnavailable, Busy, GameClosed, NoSelection };
inline ApplyGate application_gate(bool bridge_ready, bool busy, bool game_open,
                                  bool selection_supported=true) {
    if(!bridge_ready)return ApplyGate::BridgeUnavailable;
    if(busy)return ApplyGate::Busy;
    if(!game_open)return ApplyGate::GameClosed;
    if(!selection_supported)return ApplyGate::NoSelection;
    return ApplyGate::Ready;
}
inline const char* application_gate_message(ApplyGate gate) {
    switch(gate) {
    case ApplyGate::BridgeUnavailable:return "Aplicacao indisponivel: confira o estado da ponte nas Configuracoes.";
    case ApplyGate::Busy:return "Aguarde a resposta da aplicacao em andamento.";
    case ApplyGate::GameClosed:return "BloodStrike nao detectado. Abra o jogo para aplicar skins.";
    case ApplyGate::NoSelection:return "Selecione um cartao de skin com vinculo confirmado para aplicar.";
    default:return "";
    }
}
}
