#!/usr/bin/env bash
# ==============================================================================
# pTRC Framework - Discrete 1-Bit Integer Physics & Observer Windtunnel v4.6.0
# Copyright (c) 2026 Kurt Guido Wirminghaus. All Rights Reserved.
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program (see the LICENSE file in the root directory).
# If not, see <https://gnu.org>.
# ==============================================================================
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE}")" && pwd)"
echo "[1/2] Pruefe C11 Light-Universe AI (-Wall -Wextra -Werror)..."
gcc -std=c11 -O2 -Wall -Wextra -Werror -c "${SCRIPT_DIR}/ptrc_light_universe_ai.c" -o /tmp/ptrc_lu_ai.o
rm -f /tmp/ptrc_lu_ai.o
echo "[2/2] Starte Python <-> C11 Self-Learning AI Lockstep-Audit..."
python3 "${SCRIPT_DIR}/test_ptrc_light_universe_ai.py"
echo "[PASS] embedded/light_universe_ai Build- & Lockstep-Audit erfolgreich!"
