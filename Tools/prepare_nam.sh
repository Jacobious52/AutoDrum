#!/bin/sh
# Build-time dependencies only. Nothing is downloaded by the installed app.
set -eu
cd "$(dirname "$0")/.."
core=98e6836298529c130241c3a54fc990a2c841f3ec
eigen=bc3b39870ecb690a623a3f49149a358b95c5781d
mkdir -p .build/deps
cd .build/deps

fetch() {
    filename=$1
    if [ ! -f "$filename" ]; then
        curl -fsSL --proto '=https' --proto-redir '=https' --retry 3 --max-time 180 "$2" -o "$filename.partial"
        printf '%s  %s\n' "$3" "$filename.partial" | shasum -a 256 -c -
        mv "$filename.partial" "$filename"
    else
        printf '%s  %s\n' "$3" "$filename" | shasum -a 256 -c -
    fi
}

fetch "core-$core.tar.gz" "https://codeload.github.com/sdatkinson/NeuralAmpModelerCore/tar.gz/$core" \
    78bb9200775b2db303b4e998d430bb576a0bfd6d47ef6e4c42fba203336914d5
fetch "eigen-$eigen.tar.gz" "https://gitlab.com/libeigen/eigen/-/archive/$eigen/eigen-$eigen.tar.gz" \
    5f6557d1aca6e959a4b955c55f2935261fd30de59c0c79e35bc6d5cbe1de22d1
src=NeuralAmpModelerCore-$core
tar -xzf "core-$core.tar.gz" "$src/NAM" "$src/Dependencies/nlohmann" "$src/LICENSE"
tar -xzf "eigen-$eigen.tar.gz" "eigen-$eigen/Eigen" "eigen-$eigen/unsupported/Eigen" "eigen-$eigen/COPYING.*"
ln -sfn "$src" Core
ln -sfn "eigen-$eigen" Eigen

# Ship notices and unmodified source links alongside the model.
{
    printf 'NeuralAmpModelerCore\nhttps://github.com/sdatkinson/NeuralAmpModelerCore/tree/%s\n\n' "$core"
    cat Core/LICENSE
    printf '\n\nJSON for Modern C++ 3.12.0\nhttps://github.com/nlohmann/json/tree/v3.12.0\n\n'
    sed 's/^Copyright (c) 2023 Steven Atkinson.*/Copyright (c) 2013-2025 Niels Lohmann/' Core/LICENSE
    printf '\n\nEigen (unmodified headers). Source and notices available at\nhttps://gitlab.com/libeigen/eigen/-/tree/%s\n\n' "$eigen"
    cat Eigen/COPYING.README Eigen/COPYING.MPL2 Eigen/COPYING.BSD Eigen/COPYING.MINPACK Eigen/COPYING.APACHE
    sed -n '1,8p;17,18p' Eigen/unsupported/Eigen/src/FFT/kissfft_impl.h
} > NAM-Credits.txt
touch .ready
