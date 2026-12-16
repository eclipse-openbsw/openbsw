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

A data unit signal names a datatype, and the datatype owns the bit length.
:func:`check_signal_datatypes` validates the datatypes and the signal references
(run it on the schema-validated model). :func:`resolve_signal_datatypes` then
replaces the datatype name of every signal with the resolved datatype the
templates use.
"""

BUILTIN_BIT_LENGTHS = {
    "bool": 1,
    "uint8_t": 8,
    "uint16_t": 16,
    "uint32_t": 32,
    "uint64_t": 64,
}

# Kinds that generate a C++ type of their own.
EMITTED_KINDS = ("enum", "bitset")


def _check_datatype(datatype: dict) -> list[str]:
    if datatype["kind"] == "array":
        return []

    name = datatype["name"]
    kind = datatype["kind"]
    bit_length = datatype["bitLength"]
    errors: list[str] = []

    type_bits = BUILTIN_BIT_LENGTHS[datatype["underlyingType"]]
    if bit_length > type_bits:
        errors.append(
            f"datatype {name}: bitLength {bit_length} exceeds the width of "
            f"{datatype['underlyingType']} ({type_bits})"
        )

    if kind == "enum":
        for parameter in datatype["parameters"]:
            if not 0 <= parameter["value"] < 2**bit_length:
                errors.append(
                    f"datatype {name}: enumerator {parameter['name']} = "
                    f"{parameter['value']} does not fit in {bit_length} bits"
                )
    elif kind == "bitset":
        positions = [bit["position"] for bit in datatype["bits"]]
        if len(set(positions)) != len(positions):
            errors.append(f"datatype {name}: bit positions must be unique")
        for bit in datatype["bits"]:
            if bit["position"] >= bit_length:
                errors.append(
                    f"datatype {name}: bit {bit['name']} at position "
                    f"{bit['position']} does not fit in {bit_length} bits"
                )
    return errors


def check_signal_datatypes(data: dict) -> list[str]:
    """Check the datatypes and the signal references to them; return the errors."""
    datatypes = data.get("datatypes") or []
    errors: list[str] = []

    names = [datatype["name"] for datatype in datatypes]
    for name in sorted({n for n in names if names.count(n) > 1}):
        errors.append(f"datatypes: duplicate datatype {name}")
    for name in sorted(set(names) & set(BUILTIN_BIT_LENGTHS)):
        errors.append(
            f"datatypes: {name} is a built-in datatype and cannot be redefined"
        )

    for datatype in datatypes:
        errors.extend(_check_datatype(datatype))

    known = set(names) | set(BUILTIN_BIT_LENGTHS)
    for dataUnit in data.get("dataUnits") or []:
        for signal in dataUnit["signals"]:
            if signal["datatype"] not in known:
                errors.append(
                    f"data unit {dataUnit['name']}: signal {signal['name']} uses unknown "
                    f"datatype {signal['datatype']}"
                )
    return errors


def emitted_datatypes(data: dict) -> list[dict]:
    """Return the datatypes that generate a C++ type, in declaration order."""
    return [d for d in data.get("datatypes") or [] if d["kind"] in EMITTED_KINDS]


def _resolve(datatype: dict) -> dict:
    resolved = {"phyTranslation": None, **datatype}
    if datatype["kind"] == "array":
        resolved["element_bits"] = BUILTIN_BIT_LENGTHS[datatype["element_type"]]
        resolved["bitLength"] = datatype["length"] * resolved["element_bits"]
    return resolved


def resolve_signal_datatypes(data: dict) -> None:
    """Apply the namespace default and resolve each signal's datatype in place."""
    resolved_by_name = {}
    for name, bit_length in BUILTIN_BIT_LENGTHS.items():
        resolved_by_name[name] = _resolve(
            {
                "name": name,
                "kind": "bool" if name == "bool" else "integer",
                "underlyingType": name,
                "bitLength": bit_length,
            }
        )

    for datatype in data.get("datatypes") or []:
        resolved_by_name[datatype["name"]] = _resolve(datatype)

    resolved_signals = set()
    for dataUnit in data.get("dataUnits") or []:
        for signal in dataUnit["signals"]:
            if id(signal) in resolved_signals:
                continue
            resolved_signals.add(id(signal))
            signal["datatype"] = resolved_by_name[signal["datatype"]]
