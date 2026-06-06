#!/usr/bin/env bash
# =============================================================================
# check_no_gpl_libs.sh — GUARDA DE RELEASE anti-GPL (ADR-0006 / F1)
# =============================================================================
#
# O QUE FAZ
#   Roda `ldd` no binário do transcritor E nos plugins de multimedia do Qt que
#   o binário pode carregar em runtime (em especial libffmpegmediaplugin.so), e
#   FALHA (exit 1) se encontrar qualquer cadeia copyleft GPL no produto:
#     - libx264   (encoder de vídeo, GPL)
#     - libx265   (encoder de vídeo, GPL)
#     - libxvidcore (encoder de vídeo, GPL)
#     - libavcodec/format/util/swresample resolvido de /usr/lib64/ffmpeg/
#       (caminho da build RPM Fusion --enable-gpl)
#
#   O app NÃO usa esses encoders — só decodifica áudio (libav, LGPL). A presença
#   de qualquer um deles na cadeia linkada significa que o binário foi montado
#   contra a build GPL-enabled do FFmpeg (RPM Fusion), o que CONTAMINA o produto
#   (PolyForm Noncommercial NÃO é GPL-compatível). Ver ADR-0006 e
#   docs/COMPLIANCE_LICENCAS.md.
#
# ⚠️  ESTE É UM GUARDA DE *RELEASE*, NÃO DE DEV.
#   NÃO ligue ao build normal nem ao pre-commit. A máquina de dev usa RPM Fusion
#   (FFmpeg GPL-enabled) e isso é LEGAL para desenvolvimento/uso local — só a
#   DISTRIBUIÇÃO viola. Rodar este script na máquina de dev FALHARIA de propósito.
#   Rode-o APENAS no pipeline de release/empacotamento, em ambiente LIMPO com
#   ffmpeg-free/libavcodec-free instalado (sem RPM Fusion).
#
# USO
#   scripts/check_no_gpl_libs.sh [caminho-do-binario]
#   (default: ./build/transcritor)
#
# EXIT CODES
#   0  nenhuma lib GPL na cadeia (release OK)
#   1  encontrou lib GPL (release BLOQUEADO)
#   2  erro de uso / binário não encontrado / ldd ausente
# =============================================================================

set -uo pipefail

# ── Configuração ─────────────────────────────────────────────────────────────
BIN="${1:-./build/transcritor}"

# Libs GPL que NÃO podem aparecer em nenhuma cadeia (encoders de vídeo).
GPL_LIBS_REGEX='libx264|libx265|libxvidcore'

# Caminho da build GPL-enabled do FFmpeg (RPM Fusion instala em /usr/lib64/ffmpeg/).
# A build LGPL (ffmpeg-free) resolve as libs em /usr/lib64/ direto.
RPMFUSION_FFMPEG_PATH='/usr/lib64/ffmpeg/'

# Libs do libav a inspecionar quanto à origem do path.
AVLIBS_REGEX='libavcodec|libavformat|libavutil|libswresample'

# ── Cores (só se TTY) ────────────────────────────────────────────────────────
if [[ -t 1 ]]; then
  RED=$'\033[31m'; GRN=$'\033[32m'; YEL=$'\033[33m'; BLD=$'\033[1m'; RST=$'\033[0m'
else
  RED=""; GRN=""; YEL=""; BLD=""; RST=""
fi

erro()  { printf '%s[ERRO]%s %s\n'  "$RED" "$RST" "$*" >&2; }
ok()    { printf '%s[OK]%s %s\n'    "$GRN" "$RST" "$*"; }
info()  { printf '%s[..]%s %s\n'    "$YEL" "$RST" "$*"; }

# ── Pré-checagens ────────────────────────────────────────────────────────────
if ! command -v ldd >/dev/null 2>&1; then
  erro "'ldd' não encontrado. Necessário para inspecionar a cadeia de linkagem."
  exit 2
fi

if [[ ! -f "$BIN" ]]; then
  erro "Binário não encontrado: $BIN"
  erro "Uso: $0 [caminho-do-binario]  (default: ./build/transcritor)"
  exit 2
fi

printf '%s== Guarda anti-GPL (release) — ADR-0006 / F1 ==%s\n' "$BLD" "$RST"
info "Binário alvo: $BIN"

# Acumula falhas (não aborta no primeiro: relata tudo de uma vez).
FAIL=0

# -----------------------------------------------------------------------------
# inspeciona <arquivo-elf> <rótulo>
#   - ldd; se a cadeia tiver lib GPL de vídeo => FAIL
#   - se um libav* resolver de /usr/lib64/ffmpeg/ (RPM Fusion) => FAIL
# -----------------------------------------------------------------------------
inspeciona() {
  local alvo="$1" rotulo="$2"
  local saida
  saida="$(ldd "$alvo" 2>/dev/null)" || {
    info "  (ldd não conseguiu resolver '$rotulo' — pode ser plugin não-ELF; ignorado)"
    return 0
  }

  # 1) Encoders de vídeo GPL (x264/x265/xvid) — proibidos em qualquer lugar.
  local gpl_hits
  gpl_hits="$(printf '%s\n' "$saida" | grep -E "$GPL_LIBS_REGEX" || true)"
  if [[ -n "$gpl_hits" ]]; then
    erro "GPL detectado em $rotulo ($alvo):"
    printf '%s\n' "$gpl_hits" | sed 's/^/        /' >&2
    erro "  -> x264/x265/xvidcore são GPL. O produto (PolyForm Noncommercial) NÃO"
    erro "     pode ser distribuído linkado a elas. Use a build LGPL (ffmpeg-free)."
    FAIL=1
  fi

  # 2) libav* resolvido do caminho RPM Fusion (build --enable-gpl).
  local rpmfusion_hits
  rpmfusion_hits="$(printf '%s\n' "$saida" \
    | grep -E "$AVLIBS_REGEX" \
    | grep -F "$RPMFUSION_FFMPEG_PATH" || true)"
  if [[ -n "$rpmfusion_hits" ]]; then
    erro "FFmpeg da RPM Fusion (build GPL-enabled) em $rotulo ($alvo):"
    printf '%s\n' "$rpmfusion_hits" | sed 's/^/        /' >&2
    erro "  -> libav* resolvido de $RPMFUSION_FFMPEG_PATH = build --enable-gpl."
    erro "     O release deve linkar a build LGPL (ffmpeg-free, /usr/lib64/)."
    FAIL=1
  fi

  if [[ -z "$gpl_hits" && -z "$rpmfusion_hits" ]]; then
    ok "  $rotulo: sem cadeia GPL."
  fi
}

# ── 1) Binário principal ─────────────────────────────────────────────────────
info "Inspecionando binário principal..."
inspeciona "$BIN" "binário principal"

# ── 2) Plugins de multimedia do Qt (porta indireta do FFmpeg GPL) ────────────
# O Qt Multimedia carrega libffmpegmediaplugin.so em runtime; na build RPM Fusion
# ele também linka x264/x265. Descobrir o diretório de plugins do Qt e varrer os
# de multimedia.
info "Localizando plugins de multimedia do Qt..."

QT_PLUGIN_DIRS=()
if command -v qtpaths6 >/dev/null 2>&1; then
  mapfile -t _p < <(qtpaths6 --plugin-dir 2>/dev/null || true)
  QT_PLUGIN_DIRS+=("${_p[@]}")
elif command -v qtpaths >/dev/null 2>&1; then
  mapfile -t _p < <(qtpaths --plugin-dir 2>/dev/null || true)
  QT_PLUGIN_DIRS+=("${_p[@]}")
fi
# Fallbacks comuns no Fedora se qtpaths não estiver disponível.
QT_PLUGIN_DIRS+=(/usr/lib64/qt6/plugins /usr/lib/qt6/plugins)

# Deduplica plugins por path real (qtpaths + fallbacks podem apontar ao mesmo dir).
declare -A SEEN_PLUGIN=()
FOUND_PLUGIN=0
for dir in "${QT_PLUGIN_DIRS[@]}"; do
  [[ -d "$dir/multimedia" ]] || continue
  while IFS= read -r -d '' plugin; do
    real="$(readlink -f "$plugin" 2>/dev/null || printf '%s' "$plugin")"
    [[ -n "${SEEN_PLUGIN[$real]:-}" ]] && continue
    SEEN_PLUGIN[$real]=1
    FOUND_PLUGIN=1
    inspeciona "$plugin" "plugin Qt multimedia ($(basename "$plugin"))"
  done < <(find "$dir/multimedia" -maxdepth 1 -name '*.so' -print0 2>/dev/null)
done

if [[ "$FOUND_PLUGIN" -eq 0 ]]; then
  info "  Nenhum plugin de multimedia do Qt encontrado nos diretórios padrão."
  info "  (Se o release empacota plugins Qt à parte, aponte este script a eles também.)"
fi

# ── Veredito ─────────────────────────────────────────────────────────────────
echo
if [[ "$FAIL" -ne 0 ]]; then
  erro "${BLD}RELEASE BLOQUEADO:${RST}${RED} cadeia GPL encontrada no produto.${RST}"
  erro "Reconstrua o release em ambiente LIMPO (sem RPM Fusion), com ffmpeg-free/"
  erro "libavcodec-free instalado. Ver ADR-0006 e docs/COMPLIANCE_LICENCAS.md."
  exit 1
fi

ok "${BLD}Nenhuma cadeia GPL detectada. Release liberado quanto a copyleft FFmpeg.${RST}"
exit 0
