# CLAUDE.md - Guia de Estilo e Padrões

## 🏗 Arquitetura
- **Clean Architecture:** Backend (Core/IA), Middleware (Processamento), Frontend (UI/UX).
- **Injeção de Texto:** Wayland-native via DBus (`org.kde.KWin.FakeInput`).
- **Persistência:** SQLite criptografado no `AppDataLocation`.

## 🛠 Comandos Úteis
- **Build:** `mkdir -p build && cd build && cmake .. && make -j$(nproc)`
- **Deploy Fedora:** `./scripts/build-fedora.sh`
- **Testes:** `cd build && ctest`

## 🎨 Padrões de Código
- **C++20:** Uso extensivo de `std::unique_ptr`, `std::optional`, `std::string_view`.
- **Naming:** `CamelCase` para classes, `camelCase` para métodos, `snake_case` para membros privados com underscore final (`membro_`).
- **Qt:** Signal/Slots usando a nova sintaxe de ponteiro de função.
- **Dicionário:** Carregamento via JSON dinâmico; escrita permitida apenas no diretório do usuário.

## 📋 Status Atual (Sprint 6)
- **Implementados:** Barra de Ferramentas, Painel de Configurações, Exportação Inteligente, Hover/Tooltips, Stealth Mode.
- **Próximo:** T13-T17 (Novos Testes) e ID 60/61 (IA Avançada).
