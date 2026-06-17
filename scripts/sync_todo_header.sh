#!/usr/bin/env bash
#
# sync_todo_header.sh — sincroniza o cabeçalho "**Total:** ..." do TODO.md com a
# contagem REAL de status na tabela. A tabela é a fonte da verdade; o cabeçalho é
# derivado dela. Corrige o bug recorrente de contador stale (ex.: "277 IDs / 9
# abertos" enquanto a tabela já tinha 282 ✅ / 0 ⏳).
#
# Uso:
#   scripts/sync_todo_header.sh            # corrige in-place; exit 1 se mudou (modo pre-commit)
#   scripts/sync_todo_header.sh --check    # só verifica; exit 1 se divergente (não escreve)
#   scripts/sync_todo_header.sh [path]     # alvo explícito (default: <repo>/TODO.md)
#
# Robustez: conta por PADRÃO de status (`| <emoji> <Label>`) restrito às linhas de
# ID (`| **<id>** |`), NÃO por índice de coluna do awk — a tabela tem `|` embutido
# em trechos de código (ReadOwner\|WriteOwner, pyannote|ecapa, ldd | grep), o que
# desloca colunas e quebraria um parser posicional.
#
# ID-282 (W8) — automação anti-drift do cabeçalho do TODO.
set -euo pipefail

CHECK=0
TARGET=""
for arg in "$@"; do
  case "$arg" in
    --check) CHECK=1 ;;
    -h|--help) grep '^#' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) TARGET="$arg" ;;
  esac
done

# Resolve o TODO.md: arg explícito > raiz do git > diretório-pai do script.
if [[ -z "$TARGET" ]]; then
  if root=$(git rev-parse --show-toplevel 2>/dev/null); then
    TARGET="$root/TODO.md"
  else
    TARGET="$(cd "$(dirname "$0")/.." && pwd)/TODO.md"
  fi
fi

if [[ ! -f "$TARGET" ]]; then
  echo "sync_todo_header: arquivo não encontrado: $TARGET" >&2
  exit 2
fi

# Regex de uma linha de ID: começa com "| **<alfanum/-/>** |".
ID_ROW='^\| \*\*[0-9A-Za-z-]+\*\* \|'

# Conta linhas de ID que casam um padrão de status. `|| true` evita o set -e
# disparar quando grep não acha nada (exit 1 = zero ocorrências).
count_status() { # $1 = emoji ; $2 = prefixo-do-label
  grep -E "$ID_ROW" "$TARGET" | grep -cE "\| $1 $2" || true
}

total=$(grep -cE "$ID_ROW" "$TARGET" || true)
if [[ "$total" -eq 0 ]]; then
  echo "sync_todo_header: nenhuma linha de ID encontrada em $TARGET (tabela vazia?)" >&2
  exit 2
fi

done=$(count_status "✅" "Conclu")
pend=$(count_status "⏳" "Pend")
parc=$(count_status "🟡" "Parc")
andam=$(count_status "🔄" "")          # "🔄 Em andamento"
dec=$(count_status "💡" "Decis")
design=$(count_status "🎨" "Design")
verif=$(count_status "🔍" "Verific")
canc=$(count_status "🚫" "Cancel")     # cancelado/N-A/superseded — decisão fechada, fora de escopo

# Cancelados (🚫) NÃO são "não-concluídos" nem entram no denominador do %: são
# decisões fechadas sem ação pendente (ex.: faster-whisper superseded por sherpa).
ativos=$(( total - canc ))
nao=$(( total - done - canc ))

# Percentual: 100 exato quando tudo concluído; senão 1 casa decimal (sem arredondar
# 99.x pra 100, que mascararia pendência).
if [[ "$done" -eq "$ativos" ]]; then
  pct="100"
else
  pct=$(awk -v d="$done" -v t="$ativos" 'BEGIN{ printf "%.1f", (t>0)? d*100/t : 100 }')
fi

stamp=$(date +%F)

# Monta o detalhamento de não-concluídos só com as categorias > 0.
build_breakdown() {
  local parts=()
  [[ "$pend"   -gt 0 ]] && parts+=("$pend ⏳")
  [[ "$parc"   -gt 0 ]] && parts+=("$parc 🟡")
  [[ "$andam"  -gt 0 ]] && parts+=("$andam 🔄")
  [[ "$dec"    -gt 0 ]] && parts+=("$dec 💡")
  [[ "$design" -gt 0 ]] && parts+=("$design 🎨")
  [[ "$verif"  -gt 0 ]] && parts+=("$verif 🔍")
  local IFS=" + "; echo "${parts[*]}"
}

canc_str=""
[[ "$canc" -gt 0 ]] && canc_str=", ${canc} 🚫 cancelados"

if [[ "$nao" -eq 0 ]]; then
  new_line="**Total:** ${total} IDs — **${done} ✅ concluídos (100%)**, 0 não-concluídos${canc_str}. Sincronizado automaticamente em ${stamp} por \`scripts/sync_todo_header.sh\`."
else
  new_line="**Total:** ${total} IDs — ${nao} não-concluídos ($(build_breakdown)), ${done} ✅ concluídos (${pct}%)${canc_str}. Sincronizado automaticamente em ${stamp} por \`scripts/sync_todo_header.sh\`."
fi

# Linha atual do cabeçalho (primeira que começa com "**Total:**").
old_line=$(grep -m1 '^\*\*Total:\*\*' "$TARGET" || true)
if [[ -z "$old_line" ]]; then
  echo "sync_todo_header: cabeçalho '**Total:**' não encontrado em $TARGET" >&2
  exit 2
fi

# Compara ignorando só a data (a data muda todo dia; não é divergência real de
# contagem). Normaliza removendo o trecho "Sincronizado ... ." antes de comparar.
norm() { sed -E 's/ Sincronizado automaticamente em [0-9]{4}-[0-9]{2}-[0-9]{2}.*$//'; }
old_norm=$(printf '%s' "$old_line" | norm)
new_norm=$(printf '%s' "$new_line" | norm)

if [[ "$old_norm" == "$new_norm" ]]; then
  echo "sync_todo_header: OK — cabeçalho já reflete a tabela (${total} IDs, ${done} ✅, ${nao} não-concluídos)."
  exit 0
fi

echo "sync_todo_header: DIVERGÊNCIA detectada"
echo "  antigo: $old_line"
echo "  novo  : $new_line"

if [[ "$CHECK" -eq 1 ]]; then
  echo "sync_todo_header: --check ativo, não reescrevi. Rode sem --check para corrigir." >&2
  exit 1
fi

# Reescreve a linha do cabeçalho in-place de forma segura (sem regex no conteúdo:
# usa awk com troca literal da primeira linha que começa com **Total:**).
tmp=$(mktemp)
awk -v repl="$new_line" '
  !done_repl && /^\*\*Total:\*\*/ { print repl; done_repl=1; next }
  { print }
' "$TARGET" > "$tmp"
mv "$tmp" "$TARGET"

echo "sync_todo_header: cabeçalho corrigido em $TARGET"
# Exit 1 no modo fix: padrão pre-commit (aborta o commit; o usuário re-adiciona e
# commita de novo com o cabeçalho já correto).
exit 1
