# *******************************************************************************
# Copyright (c) 2026 BMW AG
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""Loads the signal ``datatypes`` of the deployment model.

A data unit signal names a datatype, and the datatype owns the bit length. Enum
and bitset datatypes refer to an ``EnumTypeDef`` or ``BitfieldTypeDef`` of a
type module, which generates the C++ type. :func:`check_signal_datatypes`
validates the datatypes and the signal references (run it on the
schema-validated model). :func:`resolve_signal_datatypes` then replaces the
datatype name of every signal with the resolved datatype the templates use.
"""

from .datatypes_loader import UNSIGNED_BIT_WIDTHS, TypeRegistry, enumerator_values

BUILTIN_BIT_LENGTHS = {"bool": 1, **UNSIGNED_BIT_WIDTHS}

# Signal datatype kind -> type module definition that generates its C++ type.
TYPE_MODULE_KINDS = {"enum": "EnumTypeDef", "bitset": "BitfieldTypeDef"}


def _find_type_def(datatype: dict, registry: TypeRegistry):
    found = registry.find(datatype["type"], "")
    if found is None or found[2]["typeName"] != TYPE_MODULE_KINDS[datatype["kind"]]:
        return None
    return found


def _check_datatype(datatype: dict, registry: TypeRegistry) -> list[str]:
    name = datatype["name"]
    kind = datatype["kind"]
    if kind == "array":
        return []

    if kind == "integer":
        underlying_type = datatype["underlyingType"]
    else:
        found = _find_type_def(datatype, registry)
        if found is None:
            return [
                f"datatype {name}: type {datatype['type']} is not a "
                f"{TYPE_MODULE_KINDS[kind]} of a type module"
            ]
        if kind == "bitset":
            return []
        type_def = found[2]
        underlying_type = type_def.get("underlyingType") or "uint32_t"

    bit_length = datatype["bitLength"]
    errors: list[str] = []
    type_bits = BUILTIN_BIT_LENGTHS[underlying_type]
    if bit_length > type_bits:
        errors.append(
            f"datatype {name}: bitLength {bit_length} exceeds the width of "
            f"{underlying_type} ({type_bits})"
        )
    if kind == "enum":
        for enumerator, value in enumerator_values(type_def):
            if not 0 <= value < 2**bit_length:
                errors.append(
                    f"datatype {name}: enumerator {enumerator} = {value} "
                    f"does not fit in {bit_length} bits"
                )
    return errors


def check_signal_datatypes(data: dict) -> list[str]:
    """Check the datatypes and the signal references to them; return the errors."""
    datatypes = data.get("datatypes") or []
    registry = TypeRegistry(data.get("typeModules") or [])
    errors: list[str] = []

    names = [datatype["name"] for datatype in datatypes]
    for name in sorted({n for n in names if names.count(n) > 1}):
        errors.append(f"datatypes: duplicate datatype {name}")
    for name in sorted(set(names) & set(BUILTIN_BIT_LENGTHS)):
        errors.append(
            f"datatypes: {name} is a built-in datatype and cannot be redefined"
        )

    for datatype in datatypes:
        errors.extend(_check_datatype(datatype, registry))

    by_name = {datatype["name"]: datatype for datatype in datatypes}
    for dataUnit in data.get("dataUnits") or []:
        includes = dataUnit.get("typeIncludes") or []
        for signal in dataUnit["signals"]:
            name = signal["datatype"]
            if name in BUILTIN_BIT_LENGTHS:
                continue
            datatype = by_name.get(name)
            if datatype is None:
                errors.append(
                    f"data unit {dataUnit['name']}: signal {signal['name']} uses unknown "
                    f"datatype {name}"
                )
                continue
            if datatype["kind"] not in TYPE_MODULE_KINDS:
                continue
            found = _find_type_def(datatype, registry)
            if found is not None and found[1]["header"] not in includes:
                errors.append(
                    f"data unit {dataUnit['name']}: signal {signal['name']} uses "
                    f"{datatype['type']} but does not list {found[1]['header']} "
                    f"in typeIncludes"
                )
    return errors


def _resolve(datatype: dict, registry: TypeRegistry) -> dict:
    resolved = {"phyTranslation": None, **datatype}
    kind = datatype["kind"]
    if kind == "array":
        resolved["element_bits"] = BUILTIN_BIT_LENGTHS[datatype["element_type"]]
        resolved["bitLength"] = datatype["length"] * resolved["element_bits"]
    elif kind in TYPE_MODULE_KINDS:
        type_ref, _, type_def = _find_type_def(datatype, registry)
        resolved["namespace"] = type_ref.namespace
        resolved["name"] = type_ref.name
        if kind == "bitset":
            resolved["bitLength"] = type_def["bitSize"]
    return resolved


def resolve_signal_datatypes(data: dict, registry: TypeRegistry) -> None:
    """Resolve each signal's datatype in place, using the type module *registry*."""
    resolved_by_name = {}
    for name, bit_length in BUILTIN_BIT_LENGTHS.items():
        resolved_by_name[name] = _resolve(
            {
                "name": name,
                "kind": "bool" if name == "bool" else "integer",
                "underlyingType": name,
                "bitLength": bit_length,
            },
            registry,
        )

    for datatype in data.get("datatypes") or []:
        resolved_by_name[datatype["name"]] = _resolve(datatype, registry)

    resolved_signals = set()
    for dataUnit in data.get("dataUnits") or []:
        for signal in dataUnit["signals"]:
            if id(signal) in resolved_signals:
                continue
            resolved_signals.add(id(signal))
            signal["datatype"] = resolved_by_name[signal["datatype"]]
