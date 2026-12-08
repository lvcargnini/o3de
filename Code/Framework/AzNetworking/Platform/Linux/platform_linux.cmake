#
# Copyright (c) Contributors to the Open 3D Engine Project.
# For complete copyright and license terms please see the LICENSE at the root of this distribution.
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
#
#

# Prevent statically linked 3rdParty OpenSSL symbols from being re-exported by shared
# libraries (e.g. libAzFramework.so) that link AzNetworking on Linux.
set(LY_LINK_OPTIONS
    INTERFACE
        -Wl,--exclude-libs,libssl.a
        -Wl,--exclude-libs,libcrypto.a
)
