# ISSUES.md - Problemas Conhecidos e Dívida Técnica

Este documento registra limitações atuais e bugs identificados que não impedem o uso básico mas precisam de atenção futura.

## 🔴 Alta Prioridade
- **Aceleração GPU (CUDA/Vulkan):** O build atual via `FetchContent` tem dificuldades em localizar `nvcc` ou `glslc` em ambientes Fedora sem as ferramentas de dev de GPU instaladas. O Whisper cai para CPU otimizada. 
    - *Impacto:* Transcrição de modelos Large é lenta em CPUs fracas.

## 🟡 Média Prioridade
- **QSS/Caminhos de Recursos:** Alguns logs reportam "No file name specified" ao carregar temas. Investigar se o `:prefix/` do `.qrc` está sendo resolvido corretamente em todas as subjanelas.
- **Validação de Microfone no Setup:** O Wizard lista os dispositivos mas não valida se o microfone selecionado está enviando áudio real (nível de entrada) antes de prosseguir.

## 🟢 Baixa Prioridade (Melhorias)
- **JSON de Siglas:** Algumas siglas no JSON padrão podem conflitar com palavras comuns. Refinar Regex para ser mais sensível ao contexto.
- **Internacionalização:** Atualmente hardcoded para Português. Preparar classes para `tr()` e arquivos `.ts`.

## ✅ Resolvidos
- **Congelamento em Transcrições Longas:** Corrigido via `QtConcurrent` e processamento assíncrono em thread de background.

---
*Atualizado em 03/04/2026.*
