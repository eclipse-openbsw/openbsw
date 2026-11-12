# *******************************************************************************
# Copyright (c) 2026 BMW AG
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""Loaders that check and prepare parts of the deployment model."""

from .connections_loader import check_connections, load_connections
from .datatypes_loader import (
    TypeRef,
    TypeRegistry,
    check_type_modules,
    load_type_modules,
    make_type_ref,
)
from .signal_datatypes_loader import (
    check_signal_datatypes,
    emitted_datatypes,
    resolve_signal_datatypes,
)

__all__ = [
    "TypeRef",
    "TypeRegistry",
    "check_connections",
    "check_type_modules",
    "load_connections",
    "check_signal_datatypes",
    "emitted_datatypes",
    "load_type_modules",
    "make_type_ref",
    "resolve_signal_datatypes",
]
