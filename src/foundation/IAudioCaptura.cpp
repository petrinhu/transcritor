#include "foundation/IAudioCaptura.hpp"

// TU âncora da porta QObject IAudioCaptura (ID-230): o destrutor out-of-line é a
// key function que emite a vtable; o AUTOMOC gera o moc desta classe a partir
// daqui (Q_OBJECT em header-only não tem onde ser compilado de outra forma).
IAudioCaptura::~IAudioCaptura() = default;
