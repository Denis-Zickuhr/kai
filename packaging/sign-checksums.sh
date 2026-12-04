#!/usr/bin/env bash
# Assina o SHA256SUMS de uma release (ed25519) para o "Buscar atualização" do Kai. Usado pelos workflows de release.
# A chave privada (PEM) vem da variável UPDATE_SIGNING_KEY; o resultado é <arquivo>.sig.
set -euo pipefail

file="${1:?usage: sign-checksums.sh <SHA256SUMS>}"
root="$(cd "$(dirname "$0")/.." && pwd)"
header="${UPDATE_PUBLIC_KEY_HEADER:-$root/src/engine/update-signing-key.h}"
[[ -n "${UPDATE_SIGNING_KEY:-}" ]] || { echo "UPDATE_SIGNING_KEY is not set"; exit 1; }

umask 077
key="$(mktemp)"
trap 'rm -f "$key"' EXIT
printf '%s\n' "$UPDATE_SIGNING_KEY" > "$key"

# A chave do secret tem que ser a que o Kai conhece: senão nenhuma instalação aceitaria a release.
expected="$(grep -oP 'kUpdateSigningPublicKey\[\] = "\K[^"]+' "$header")"
actual="$(openssl pkey -in "$key" -pubout -outform DER | tail -c 32 | base64)"
[[ "$actual" == "$expected" ]] || { echo "The signing key does not match src/engine/update-signing-key.h"; exit 1; }

openssl pkeyutl -sign -rawin -inkey "$key" -in "$file" -out "$file.sig"
echo "Signed $file"
