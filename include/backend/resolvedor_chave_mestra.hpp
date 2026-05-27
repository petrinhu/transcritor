#pragma once

#include "foundation/IArmazenamentoSeguro.hpp"
#include <QString>
#include <expected>

class QSettings;

/**
 * @brief Resolve a chave-mestra do banco a partir do keystore, migrando do legado
 *        QSettings quando necessário (ID-169, ADR-0002).
 *
 * INVARIANTE CRÍTICA: a chave devolvida é a senha do Argon2id que abre bancos já
 * criados. Ela NÃO pode mudar 1 byte na migração — senão a KEK muda e o banco
 * existente fica ilegível. A migração só MOVE o local de guarda do mesmo valor.
 *
 * Fail-secure: se o keyring está indisponível/bloqueado, NÃO gera chave nova
 * (retorna unexpected ou cai no fallback legado somente-leitura). Confundir
 * "indisponível" com "inexistente" destruiria o acesso ao banco.
 */
namespace ChaveMestra {

/// Nome da entrada da chave-mestra no keystore.
inline constexpr const char* kEntradaKeystore = "master_key";

/**
 * @brief Resolve a chave-mestra (base64 de 32 bytes), com migração idempotente.
 *
 * Ordem: keystore → (se vazio) migra legado QSettings → (se vazio) gera nova.
 * Migração faz read-after-write antes de apagar o QSettings — nunca há janela
 * em que a chave não esteja em lugar nenhum.
 *
 * @param store         port de armazenamento seguro (injetado).
 * @param settings      QSettings de onde ler/apagar a chave legada.
 * @param chaveLegada   nome da chave legada no QSettings (SK::kBackupChave).
 * @return chave-mestra em base64, ou erro (fail-secure).
 */
[[nodiscard]] std::expected<QString, ErroArmazenamento>
resolver(IArmazenamentoSeguro& store, QSettings& settings, const QString& chaveLegada);

/**
 * @brief Chave-mestra do processo, resolvida UMA VEZ (lazy, thread-safe) via keystore
 *        do SO, migrando do QSettings legado (SK::kBackupChave). Cacheia em memória.
 *
 * Cola de composição (usa ArmazenamentoSeguroKeychain concreto). Os múltiplos
 * consumidores (JanelaPrincipal, MotorDiarizacao, DoctorLock) chamam isto em vez de
 * ler QSettings direto — o primeiro a rodar migra (idempotente), os demais leem o cache.
 *
 * @return chave em base64, ou QString() vazio se o keyring está indisponível e não há
 *         legado (fail-secure — o chamador NÃO deve gerar chave própria).
 */
[[nodiscard]] QString doProcesso();

}  // namespace ChaveMestra
