# GODS_LAWS.md: transcritor

> Ordens do líder para este projeto. Cada lei tem um gatilho, conferido no momento da ação.

## Protocolo de uso

1. Antes de agir, confira o índice de gatilhos do `CLAUDE.md` deste projeto; se um gatilho casa, leia a lei inteira antes do primeiro comando.
2. Siga o protocolo de uso do `~/.claude/GODS_LAWS.md`. No que este arquivo silencia, vale a lei global; `L-NN` sem prefixo é lei global e `TR-NN` é lei daqui. A referência completa de regras está em `docs/CONTRACT.md` e `docs/ARCHITECTURE.md`.

---

## TR-01

**Data:** regra permanente.

Siga a arquitetura **hexagonal + Clean Arch**: isole por interfaces, trate UI e infraestrutura como adaptadores, e não aceite nenhuma violação de camada. Aplique **SOLID estrito**: SRP, OCP, LSP, ISP (≤5 métodos) e DIP (abstrações).

## TR-02

**Data:** regra permanente.

Seja **Wayland-native**: use DBus exclusivamente para a injeção (`org.kde.KWin.FakeInput`), com zero X11.

## TR-03

**Data:** regra permanente.

Escreva **C++23**: smart pointers, RAII, Rule of Five/Zero, nenhum raw pointer owning, e `std::expected<T,E>` para retornos que podem falhar.

## TR-04

**Data:** regra permanente.

Mantenha o app **Zero-Cloud**: 100% offline, sem APIs externas; os modelos são baixados pelo Wizard.

## TR-05

**Data:** regra permanente.

- **Criptografia obrigatória:** cifre com AES-256-GCM, com seed aleatória, **toda** informação médica.
- **LGPD:** anonimize antes de logar e faça expurgo seguro de dados.
