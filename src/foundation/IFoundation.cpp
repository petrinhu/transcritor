#include "foundation/IFoundation.hpp"

// TU âncora da porta QObject IFoundation (ID-158, ADR-0001): o destrutor
// out-of-line é a key function que emite a vtable; o AUTOMOC gera o moc a partir
// daqui (Q_OBJECT header-only não linka sozinho).
IFoundation::~IFoundation() = default;
