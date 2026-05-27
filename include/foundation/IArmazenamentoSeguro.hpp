#pragma once

#include <QString>
#include <expected>
#include <optional>

/**
 * @brief Erros distinguíveis de armazenamento seguro (ID-169).
 *
 * Fail-secure por tipo: "não existe" (optional vazio em recuperar) NUNCA pode ser
 * confundido com "indisponível/bloqueado" (unexpected). Tratar indisponível como
 * vazio levaria o app a gerar chave-mestra nova → KEK derivada diferente → banco
 * existente fica PERMANENTEMENTE ilegível.
 */
enum class ErroArmazenamento {
    Indisponivel,   ///< keyring/D-Bus ausente (headless/CI) — NÃO é "não encontrado"
    Bloqueado,      ///< wallet trancado e usuário não destrancou
    FalhaBackend,   ///< erro do Secret Service/KWallet
    Cancelado       ///< usuário cancelou o prompt de destravamento
};

/**
 * @brief Port: armazenamento seguro de segredos (ID-169, ADR-0002).
 *
 * Camada: Foundation. Interface PURA (ADR-0001 §4 — pull síncrono, sem sinais).
 * ISP: 4 métodos. Implementado por: ArmazenamentoSeguroKeychain (Backend, QtKeychain).
 * Substitui a guarda da chave-mestra em QSettings texto-claro pelo keyring cifrado
 * do SO (Secret Service / KWallet), destrancado pela sessão de login.
 */
class IArmazenamentoSeguro {
public:
    virtual ~IArmazenamentoSeguro() = default;

    /// Grava (sobrescreve) o segredo sob `chave`. O chamador deve zerar o segredo após uso.
    [[nodiscard]] virtual std::expected<void, ErroArmazenamento>
        armazenar(const QString& chave, const QString& segredo) = 0;

    /// Recupera. `nullopt` = chave inexistente (sucesso sem valor — primeiro boot/migração).
    /// `unexpected` = erro real (indisponível/bloqueado) → fail-secure: NÃO gerar banco novo.
    [[nodiscard]] virtual std::expected<std::optional<QString>, ErroArmazenamento>
        recuperar(const QString& chave) = 0;

    /// Remove o segredo sob `chave` (idempotente — remover inexistente é sucesso).
    [[nodiscard]] virtual std::expected<void, ErroArmazenamento>
        remover(const QString& chave) = 0;

    /// true se o keyring está acessível nesta sessão (D-Bus + wallet disponíveis).
    [[nodiscard]] virtual bool disponivel() const = 0;
};
