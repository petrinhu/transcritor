#include "foundation/IAnalisadorPosSessao.hpp"

// TU âncora da porta QObject IAnalisadorPosSessao (W-M2, cf. ID-155): o destrutor
// out-of-line é a key function que emite a vtable; o AUTOMOC gera o moc desta
// classe a partir daqui (Q_OBJECT em header-only não tem onde ser compilado).
IAnalisadorPosSessao::~IAnalisadorPosSessao() = default;
