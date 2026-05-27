#include "foundation/IDownloadModelos.hpp"

// TU âncora da porta QObject IDownloadModelos (ID-155): o destrutor out-of-line é
// a key function que emite a vtable; o AUTOMOC gera o moc desta classe a partir
// daqui (Q_OBJECT em header-only não tem onde ser compilado de outra forma).
IDownloadModelos::~IDownloadModelos() = default;
