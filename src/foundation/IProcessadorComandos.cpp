#include "foundation/IProcessadorComandos.hpp"

// TU âncora da porta QObject IProcessadorComandos (ID-183): o destrutor out-of-line
// é a key function que emite a vtable; o AUTOMOC gera o moc desta classe a partir
// daqui (Q_OBJECT em header-only não tem onde ser compilado de outra forma).
IProcessadorComandos::~IProcessadorComandos() = default;
