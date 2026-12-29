/**
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

export module value_representation;

import std;

// This one-line file is to resolve a circular dependency between object, chunk, and value.

/* NaN-boxed runtime value. */
export using Value = std::uint64_t;
