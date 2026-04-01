# instructions.md - Instruções para Agentes de IA

Este documento orienta como qualquer IA deve interagir com este projeto.

## 🎯 Objetivo
Manter o Transcritor Médico como uma ferramenta C++20/Qt6 robusta, focada em privacidade médica e performance nativa em Wayland.

## ⚠️ Restrições Críticas
- **NUNCA** usar `xdotool` ou comandos X11. Use DBus/Wayland.
- **NUNCA** comprometer a criptografia AES no backup de emergência.
- **SEMPRE** seguir o fluxo: Pesquisa -> Estratégia -> Execução -> Validação.
- **SEMPRE** atualizar o `GEMINI.md` após qualquer tarefa de implementação.

## 🧪 Estratégia de Testes
Siga rigorosamente o `TESTES.md` para os IDs T1 a T12. Para os novos testes T13-T17, utilize scripts CLI (Python/Bash) para validação automática de ambiente e performance.

## 🚀 Fluxo de Trabalho
1. Verifique a tabela de pendências em `GEMINI.md`.
2. Execute o build para garantir que o estado inicial é estável.
3. Implemente a funcionalidade com testes unitários ou scripts de validação.
4. Realize o deploy e atualize a tabela.
