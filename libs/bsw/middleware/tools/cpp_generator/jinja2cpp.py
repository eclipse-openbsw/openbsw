#!/bin/env python3
# *******************************************************************************
# Copyright (c) 2026 BMW AG
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""Generate C++ files from YAML properties using predefined template mappings.

Usage:
    python jinja2cpp.py --input <base_dir> --output <base_dir> [--deployment-yaml <yaml_file>] [--clang-format-config <config_file>]

The script will generate all configured file types:
- Queue definitions (queue_definitions.h/cpp)
- Allocator definitions (allocator_selector_definitions.cpp)
- Cluster ID (cluster_id.h)
- Cluster connections (cluster_*.h/cpp)
- Services (service_*.h/cpp)
- Data unit types and configured readers and writers

Arguments:
    --input                 Base input directory containing templates/ subdirectory
    --output                Base output directory where generated code will be written
    --deployment-yaml       Optional path to a deployment YAML file overriding
                           templates/properties/deployment.yaml
    --clang-format-config   Optional path to clang-format configuration file
                           If not provided, searches for .clang-format in repository root

Input structure (relative to input base dir):
    templates/properties/    # Property YAML files
    templates/schemas/       # Validation schema files
    templates/jinja/         # Jinja2 template files

Output structure (relative to output base dir):
    include/generated_code/  # Generated header files
    src/generated_code/      # Generated source files
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import yaml
from jinja2 import Environment, FileSystemLoader
from jsonschema import validate, ValidationError

from filters import register_filters
from loaders import (
    check_connections,
    check_signal_datatypes,
    check_type_modules,
    emitted_datatypes,
)
from model_enricher import enrich_model

_SCRIPT_DIR = Path(os.path.dirname(os.path.abspath(__file__)))


class _DotDict(dict):
    """dict subclass that allows attribute-style access (nested)."""

    def __getattr__(self, name):
        try:
            return self[name]
        except KeyError:
            raise AttributeError(f"No attribute '{name}'") from None

    def __setattr__(self, name, value):
        self[name] = value

    # Identity hash so Jinja's `unique` filter can de-duplicate model objects.
    def __hash__(self):
        return id(self)


def _to_dot_dict(obj, _memo=None):
    """Recursively convert dicts to _DotDict so Jinja dot-notation works.

    YAML anchors/aliases stay shared objects, so a cluster referenced from
    several places is one object.
    """
    memo = {} if _memo is None else _memo
    if id(obj) in memo:
        return memo[id(obj)]
    if isinstance(obj, dict):
        result = memo[id(obj)] = _DotDict()
        result.update({k: _to_dot_dict(v, memo) for k, v in obj.items()})
        return result
    if isinstance(obj, list):
        result = memo[id(obj)] = []
        result.extend(_to_dot_dict(item, memo) for item in obj)
        return result
    return obj


def load_yaml(yaml_path: Path) -> dict:
    """Load and return the YAML file as a nested _DotDict structure."""
    with open(yaml_path, "r") as fh:
        data = yaml.safe_load(fh)
    if not isinstance(data, dict):
        raise ValueError(
            f"Expected a YAML mapping at the top level, got {type(data).__name__}"
        )
    return _to_dot_dict(data)


def validate_data(data: dict, schema_path: Path) -> list[str]:
    """Validate *data* against the JSON Schema at *schema_path*.

    Returns a list of error messages (empty on success).
    """
    with open(schema_path, "r") as fh:
        schema = yaml.safe_load(fh)

    errors: list[str] = []
    try:
        validate(instance=dict(data), schema=schema)
        print(f" ✓ Schema validation passed: {schema_path.name}")
    except ValidationError as exc:
        errors.append(
            f"{schema_path.name}: {exc.message} (path: {list(exc.absolute_path)})"
        )
    return errors


def load_input_data(input_base: Path, deployment_yaml: Path | None = None) -> dict:
    """Load and return the deployment.yaml data as the single source of truth."""
    deployment_file = deployment_yaml

    if not deployment_file.exists():
        raise FileNotFoundError(f"deployment.yaml not found: {deployment_file}")

    def _safe_len(value: object) -> int:
        return len(value) if value is not None else 0

    try:
        data = load_yaml(deployment_file)
        print(
            f"✓ Loaded deployment data: {_safe_len(getattr(data, 'services', []))} services, "
            f"{_safe_len(getattr(data, 'clusters', []))} clusters, "
            f"{_safe_len(getattr(data, 'connections', []))} connections, "
            f"{_safe_len(getattr(data, 'allocators', None))} allocators, "
            f"{_safe_len(getattr(data, 'dataUnits', []))} data units"
        )
        return data
    except Exception as e:
        raise RuntimeError(f"Error loading deployment.yaml: {e}")


def render_template_with_context(
    template_base: Path, template_name: str, context: dict, output_path: Path
) -> None:
    """Render a template (relative to *template_base*) and write it to output path."""
    env = Environment(
        loader=FileSystemLoader(searchpath=str(template_base)),
        trim_blocks=True,
        lstrip_blocks=True,
        keep_trailing_newline=True,
    )
    register_filters(env)

    # Set the context as globals
    for key, value in context.items():
        env.globals[key] = value

    try:
        output_path.parent.mkdir(parents=True, exist_ok=True)
        template = env.get_template(template_name)
        template.stream().dump(str(output_path))
        print(f"  Generated: {output_path}")
    except Exception as e:
        raise RuntimeError(f"Error rendering template {template_name}: {e}")


# Generated only when the deployment declares an enum or bitset datatype.
SIGNAL_DATATYPES_TEMPLATE = "sig/datatypes.h.jinja"

# Template generation configuration
TEMPLATE_CONFIG = {
    "global": [
        (
            "shm/allocator_selector_definitions.cpp.jinja",
            "AllocatorSelectorDefinitions.cpp",
            "src/generated_code",
        ),
        ("cluster_id.h.jinja", "ClusterId.h", "include/generated_code/middleware"),
        (
            "shm/allocators_definitions.h.jinja",
            "AllocatorsDefinitions.h",
            "include/generated_code/middleware/shm",
        ),
        ("shm/config.h.jinja", "Config.h", "include/generated_code/middleware/shm"),
        ("shm/config.cpp.jinja", "Config.cpp", "src/generated_code/shm"),
        (
            "shm/queue_definitions.h.jinja",
            "QueueDefinitions.h",
            "include/generated_code/middleware/shm",
        ),
        (
            "shm/pdu_definitions.h.jinja",
            "PduDefinitions.h",
            "include/generated_code/middleware/shm",
        ),
        (
            SIGNAL_DATATYPES_TEMPLATE,
            "Datatypes.h",
            "include/generated_code/middleware/sig",
        ),
    ],
    "per_cluster": [
        (
            "svc/cluster_srcCluster.h.jinja",
            "{}Cluster.h",
            "include/generated_code/middleware",
        ),
        ("svc/cluster_srcCluster.cpp.jinja", "{}Cluster.cpp", "src/generated_code"),
    ],
    "per_service": [
        ("svc/common.h.jinja", "{}Common.h", "include/generated_code/{}"),
        ("svc/proxy.h.jinja", "{}Proxy.h", "include/generated_code/{}"),
        (
            "mock/svc/proxy_mock.h.jinja",
            "{}ProxyMock.h",
            "include/generated_code/{}",
        ),
        ("svc/skeleton.h.jinja", "{}Skeleton.h", "include/generated_code/{}"),
        (
            "mock/svc/skeleton_mock.h.jinja",
            "{}SkeletonMock.h",
            "include/generated_code/{}",
        ),
        ("svc/common.cpp.jinja", "{}Common.cpp", "src/generated_code/{}"),
        ("svc/proxy.cpp.jinja", "{}Proxy.cpp", "src/generated_code/{}"),
        ("svc/skeleton.cpp.jinja", "{}Skeleton.cpp", "src/generated_code/{}"),
    ],
    "per_type_module": [
        ("datatypes.h.jinja", "{}", "include/generated_code"),
    ],
    "per_data_unit": [
        ("sig/common_interface.h.jinja", "{}Common.h", "include/generated_code/{}"),
        ("sig/reader_interface.h.jinja", "{}Reader.h", "include/generated_code/{}"),
        (
            "mock/sig/reader_interface_mock.h.jinja",
            "{}ReaderMock.h",
            "include/generated_code/{}",
        ),
        ("sig/reader_interface.cpp.jinja", "{}Reader.cpp", "src/generated_code/{}"),
        ("sig/writer_interface.h.jinja", "{}Writer.h", "include/generated_code/{}"),
        ("sig/writer_interface.cpp.jinja", "{}Writer.cpp", "src/generated_code/{}"),
    ],
}

PDU_MOCK_TEMPLATE_OVERRIDES = {
    "sig/common_interface.h.jinja": "sig/common_interface.h.jinja",
    "sig/reader_interface.h.jinja": "sig/reader_interface.h.jinja",
    "mock/sig/reader_interface_mock.h.jinja": "mock/sig/reader_interface_mock.h.jinja",
    "sig/reader_interface.cpp.jinja": "mock/sig/reader_interface_mock.cpp.jinja",
}
MOCK_HEADER_TEMPLATE = "mock/sig/reader_interface_mock.h.jinja"


# In mock generation mode a normal per-service template is replaced by its
# `mock/svc/<name>_mock` variant while keeping the same output filename. The
# variant delegates the generated implementation to the mock singleton (the *.cpp
# entries). Proxy attributes/events are concrete classes whose method bodies are
# swapped at link time, so no header swap is required.
MOCK_TEMPLATE_OVERRIDES = {
    "svc/common.h.jinja": "svc/common.h.jinja",
    "svc/proxy.h.jinja": "svc/proxy.h.jinja",
    "mock/svc/proxy_mock.h.jinja": "mock/svc/proxy_mock.h.jinja",
    "svc/skeleton.h.jinja": "svc/skeleton.h.jinja",
    "mock/svc/skeleton_mock.h.jinja": "mock/svc/skeleton_mock.h.jinja",
    "svc/proxy.cpp.jinja": "mock/svc/proxy_mock.cpp.jinja",
    "svc/skeleton.cpp.jinja": "mock/svc/skeleton_mock.cpp.jinja",
}

# Global templates that are also generated in mock mode.
MOCK_GLOBAL_TEMPLATES = {
    "cluster_id.h.jinja",
    "shm/allocators_definitions.h.jinja",
    "shm/config.h.jinja",
    SIGNAL_DATATYPES_TEMPLATE,
}


def _service_generation_mode(service) -> str:
    """Return generation mode for a service.

    Supported modes:
    - normal: generate regular proxy + skeleton files
    - mock: generate only templates under templates/jinja/mock
    """
    mode = str(getattr(service, "generation_mode", "")).strip().lower()
    if mode in {"normal", "mock"}:
        return mode

    return "normal"


def _data_unit_generation_mode(dataUnit) -> str:
    """Return generation mode for a data unit reader (normal or mock)."""
    mode = str(getattr(dataUnit, "generation_mode", "")).strip().lower()
    return mode if mode in {"normal", "mock"} else "normal"


def _has_mock_mode_service(input_data) -> bool:
    """Return True if at least one service requests mock generation mode."""
    return any(
        _service_generation_mode(service) == "mock"
        for service in getattr(input_data, "services", [])
    )


def _check_allocators(data) -> list[str]:
    """Check allocator names, the single default and the services' allocator references."""
    allocators = getattr(data, "allocators", [])
    errors: list[str] = []
    names = [a.name for a in allocators]
    if len({n.lower() for n in names}) != len(names):
        errors.append("allocators: names must be unique (case-insensitive)")
    defaults = [a.name for a in allocators if a.get("default")]
    if len(defaults) != 1:
        errors.append(
            f"allocators: exactly one allocator must set default: true, found {len(defaults)}"
        )
    for service in getattr(data, "services", []):
        ref = service.deployment.get("MemoryAllocator")
        if ref is not None and ref not in names:
            errors.append(f"service {service.name}: unknown MemoryAllocator '{ref}'")
    return errors


def _resolve_memory_allocators(data) -> None:
    """Turn each service's MemoryAllocator name into an object with a ``name`` attribute."""
    for service in getattr(data, "services", []):
        ref = service.deployment.get("MemoryAllocator")
        if ref is not None:
            service.deployment["MemoryAllocator"] = _DotDict(name=ref)


def build_context(input_data: dict, **additional) -> dict:
    """Build the standard template context with optional additional variables."""
    dataUnits = getattr(input_data, "dataUnits", [])
    context = {
        "clusters": input_data.clusters,
        "services": input_data.services,
        "connections": input_data.connections,
        "cores": getattr(input_data, "cores", []),
        "allocators": getattr(input_data, "allocators", []),
        "dataUnits": dataUnits,
        "has_pdu_ids": any("pdu_id" in dataUnit for dataUnit in dataUnits),
        "outbound_pdu_queue_size": getattr(input_data, "outbound_pdu_queue_size", None),
        "signalDatatypes": emitted_datatypes(input_data),
        "typeModules": getattr(input_data, "typeModules", None) or [],
    }
    context.update(additional)
    return context


def generate_files(
    template_type: str,
    input_data: dict,
    input_base: Path,
    output_base: Path,
    items=None,
    item_key: str = None,
) -> None:
    """Unified file generation function for all template types."""
    print(f"Generating {template_type.replace('_', '-')} files...")

    template_base = input_base / "templates/jinja"
    mappings = TEMPLATE_CONFIG[template_type]

    # Determine what to iterate over
    if items is None:
        items = [None]  # Single iteration for global files

    for item in items:
        context = build_context(input_data)
        if item_key and item:
            context[item_key] = item
            if hasattr(item, "name"):
                print(f"  Processing {item_key}: {item.name}")
        if template_type == "per_service":
            context["mock"] = _service_generation_mode(item) == "mock"
        if template_type == "per_type_module":
            context["typeIncludes"] = item.get("includes") or []

        for template_name, output_pattern, output_dir_pattern in mappings:
            resolved_template_name = template_name

            if template_type == "global" and _has_mock_mode_service(input_data):
                if template_name not in MOCK_GLOBAL_TEMPLATES:
                    continue
            if (
                template_type == "global"
                and template_name == SIGNAL_DATATYPES_TEMPLATE
                and not emitted_datatypes(input_data)
            ):
                continue

            if template_type == "per_service":
                service_mode = _service_generation_mode(item)

                # normal: full regular service file set
                # mock: generate only templates that live under templates/jinja/mock
                if service_mode == "normal" and template_name in (
                    "mock/svc/proxy_mock.h.jinja",
                    "mock/svc/skeleton_mock.h.jinja",
                ):
                    continue
                if service_mode == "mock":
                    if template_name not in MOCK_TEMPLATE_OVERRIDES:
                        continue
                    resolved_template_name = MOCK_TEMPLATE_OVERRIDES[template_name]
            if template_type == "per_data_unit":
                data_unit_mode = _data_unit_generation_mode(item)
                if data_unit_mode == "normal" and template_name == MOCK_HEADER_TEMPLATE:
                    continue
                if data_unit_mode == "mock":
                    if template_name not in PDU_MOCK_TEMPLATE_OVERRIDES:
                        continue
                    resolved_template_name = PDU_MOCK_TEMPLATE_OVERRIDES[template_name]
            if template_type == "per_data_unit" and (
                not getattr(item, "namespace", None)
                or not getattr(getattr(item, "headers", None), "common", None)
                or (
                    template_name.startswith("sig/writer_interface.")
                    and not getattr(getattr(item, "headers", None), "writer", None)
                )
            ):
                continue
            template_path = template_base / resolved_template_name

            if not template_path.exists():
                print(f"  Skipping template (not found): {template_name}")
                continue

            # Generate output paths based on template type
            if template_type == "global":
                output_filename = output_pattern
                output_dir = output_base / output_dir_pattern
            elif template_type == "per_cluster":
                output_filename = output_pattern.format(item.name)
                output_dir = output_base / output_dir_pattern
            elif template_type == "per_connection":
                src_name = item.sourceCluster.name
                tgt_name = item.targetCluster.name
                output_filename = output_pattern.format(src_name, tgt_name)
                output_dir = output_base / output_dir_pattern
            elif template_type == "per_service":
                service_name = getattr(item, "filename", item.name)
                namespace_path = (
                    item.namespace.replace("::", "/").lower()
                    if hasattr(item, "namespace")
                    else ""
                )
                output_filename = output_pattern.format(service_name)
                output_dir = output_base / output_dir_pattern.format(namespace_path)
            elif template_type == "per_type_module":
                output_filename = output_pattern.format(item.header)
                output_dir = output_base / output_dir_pattern
            elif template_type == "per_data_unit":
                namespace_path = (
                    item.namespace.replace("::", "/").lower()
                    if hasattr(item, "namespace")
                    else ""
                )
                output_filename = output_pattern.format(item.name)
                output_dir = output_base / output_dir_pattern.format(namespace_path)

            output_path = output_dir / output_filename
            render_template_with_context(
                template_base, resolved_template_name, context, output_path
            )


def _resolve_output_paths(input_data) -> list[str]:
    """Return the output file paths a generation run would produce for *input_data*.

    Paths are relative to the output base directory and use forward slashes
    (e.g. ``include/generated_code/middleware/ClusterId.h``). Nothing is rendered
    or written; only the output layout is computed.

    This mirrors the filtering and naming logic of :func:`generate_files` so that
    build systems can declare the exact set of generated outputs up front.
    Keep this in sync with :func:`generate_files`.
    """
    outputs: list[str] = []
    has_mock = _has_mock_mode_service(input_data)

    def _emit(template_type: str, item=None) -> None:
        for template_name, output_pattern, output_dir_pattern in TEMPLATE_CONFIG[
            template_type
        ]:
            if template_type == "global" and has_mock:
                if template_name not in MOCK_GLOBAL_TEMPLATES:
                    continue
            if (
                template_type == "global"
                and template_name == SIGNAL_DATATYPES_TEMPLATE
                and not emitted_datatypes(input_data)
            ):
                continue

            if template_type == "per_service":
                service_mode = _service_generation_mode(item)
                if service_mode == "normal" and template_name in (
                    "mock/svc/proxy_mock.h.jinja",
                    "mock/svc/skeleton_mock.h.jinja",
                ):
                    continue
                if (
                    service_mode == "mock"
                    and template_name not in MOCK_TEMPLATE_OVERRIDES
                ):
                    continue
            if template_type == "per_data_unit":
                data_unit_mode = _data_unit_generation_mode(item)
                if data_unit_mode == "normal" and template_name == MOCK_HEADER_TEMPLATE:
                    continue
                if (
                    data_unit_mode == "mock"
                    and template_name not in PDU_MOCK_TEMPLATE_OVERRIDES
                ):
                    continue
            if template_type == "per_data_unit" and (
                not getattr(item, "namespace", None)
                or not getattr(getattr(item, "headers", None), "common", None)
                or (
                    template_name.startswith("sig/writer_interface.")
                    and not getattr(getattr(item, "headers", None), "writer", None)
                )
            ):
                continue

            if template_type == "global":
                output_filename = output_pattern
                output_dir = output_dir_pattern
            elif template_type == "per_cluster":
                output_filename = output_pattern.format(item.name)
                output_dir = output_dir_pattern
            elif template_type == "per_connection":
                output_filename = output_pattern.format(
                    item.sourceCluster.name, item.targetCluster.name
                )
                output_dir = output_dir_pattern
            elif template_type == "per_service":
                service_name = getattr(item, "filename", item.name)
                namespace_path = (
                    item.namespace.replace("::", "/").lower()
                    if hasattr(item, "namespace")
                    else ""
                )
                output_filename = output_pattern.format(service_name)
                output_dir = output_dir_pattern.format(namespace_path)
            elif template_type == "per_type_module":
                output_filename = output_pattern.format(item.header)
                output_dir = output_dir_pattern
            elif template_type == "per_data_unit":
                namespace_path = item.namespace.replace("::", "/").lower()
                output_filename = output_pattern.format(item.name)
                output_dir = output_dir_pattern.format(namespace_path)

            outputs.append(f"{output_dir}/{output_filename}")

    _emit("global")
    if not has_mock:
        for cluster in getattr(input_data, "clusters", []):
            _emit("per_cluster", cluster)
    for module in getattr(input_data, "typeModules", None) or []:
        _emit("per_type_module", module)
    for service in getattr(input_data, "services", []):
        _emit("per_service", service)
    for dataUnit in getattr(input_data, "dataUnits", []):
        _emit("per_data_unit", dataUnit)

    return outputs


def clean_previous_generated_files(output_base: Path) -> None:
    """Delete previously generated output directories before a new generation run."""
    generated_dirs = [
        output_base / "include/generated_code",
        output_base / "src/generated_code",
    ]

    print("Cleaning previously generated files...")
    for generated_dir in generated_dirs:
        if generated_dir.exists():
            shutil.rmtree(generated_dir)
            print(f"  Removed: {generated_dir}")


def format_cpp_files(output_base: Path, clang_format_config: Path = None) -> None:
    """Run clang-format on all generated C++ files (.h, .hpp, .cpp)."""
    cpp_extensions = {".h", ".hpp", ".cpp"}
    cpp_files = []

    # Find all C++ files in the generated directories
    for root, dirs, files in os.walk(output_base):
        for file in files:
            if Path(file).suffix in cpp_extensions:
                cpp_files.append(Path(root) / file)

    if not cpp_files:
        print("No C++ files found to format")
        return

    print(f"\nFormatting {len(cpp_files)} C++ files with clang-format...")

    # Run clang-format in-place on all found files
    try:
        # Use provided config or search for .clang-format in repo root
        if clang_format_config and clang_format_config.exists():
            style_arg = f"--style=file:{clang_format_config}"
        else:
            # Find the repository root (where .clang-format should be located)
            repo_root = Path(__file__).resolve()
            while (
                repo_root.parent != repo_root
                and not (repo_root / ".clang-format").exists()
            ):
                repo_root = repo_root.parent

            clang_format_path = repo_root / ".clang-format"
            if clang_format_path.exists():
                style_arg = f"--style=file:{clang_format_path}"
            else:
                style_arg = "--style=file"  # fallback to default search

        cmd = ["clang-format", "-i", style_arg] + [str(f) for f in cpp_files]
        result = subprocess.run(cmd, check=True, capture_output=True, text=True)
        print("✓ Successfully formatted all C++ files")
    except subprocess.CalledProcessError as e:
        print(f"Warning: clang-format failed: {e}", file=sys.stderr)
        if e.stderr:
            print(f"  Error output: {e.stderr.strip()}", file=sys.stderr)
    except FileNotFoundError:
        print(
            "Warning: clang-format not found in PATH, skipping formatting",
            file=sys.stderr,
        )
        print("  Install with: sudo apt install clang-format", file=sys.stderr)
        print("  Or ensure clang-format is available in your PATH", file=sys.stderr)


def parse_args(argv=None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Generate C++ files from YAML properties using predefined template mappings.",
    )
    parser.add_argument(
        "--input",
        type=Path,
        required=True,
        help="Base input directory containing templates/ subdirectory with properties/, schemas/, and jinja/ folders.",
    )
    parser.add_argument(
        "--output",
        type=Path,
        required=False,
        help="Base output directory where include/generated_code/ and src/generated_code/ will be created. Required unless --list-outputs is given.",
    )
    parser.add_argument(
        "--list-outputs",
        action="store_true",
        help="Print the relative paths of all files a generation run would produce for the given deployment YAML (one per line) and exit, without rendering or writing anything. Used to declare the generated output set to build systems.",
    )
    parser.add_argument(
        "--deployment-yaml",
        type=Path,
        required=True,
        help="Deployment YAML file",
    )
    parser.add_argument(
        "--clang-format-config",
        type=Path,
        help="Path to clang-format configuration file. If not provided, searches for .clang-format in repository root.",
    )
    parser.add_argument(
        "--no-clean",
        action="store_true",
        help="Preserve existing generated files and skip deleting include/generated_code and src/generated_code before generation.",
    )
    parser.add_argument(
        "--generation-mode",
        choices=["normal", "mock"],
        default="normal",
        help="Default generation mode. Set to 'normal' for full service generation, or 'mock' to generate only templates from templates/jinja/mock (default: normal).",
    )
    return parser.parse_args(argv)


def main(argv=None) -> int:
    args = parse_args(argv)

    input_base = args.input.resolve()

    if not input_base.is_dir():
        print(f"error: Input directory not found: {input_base}", file=sys.stderr)
        return 1

    def _validate_input_data(input_data) -> bool:
        """Validate loaded deployment data against schema and allocator constraints."""
        schema_path = input_base / "templates/schemas/deployment.yaml"
        if schema_path.exists():
            validation_errors = validate_data(input_data, schema_path)
            if validation_errors:
                print("\nValidation errors:", file=sys.stderr)
                for error in validation_errors:
                    print(f"  - {error}", file=sys.stderr)
                return False
        else:
            print(f"Warning: Schema not found at {schema_path}, skipping validation")

        allocator_errors = (
            _check_allocators(input_data)
            + check_type_modules(input_data)
            + check_connections(input_data)
            + check_signal_datatypes(input_data)
        )
        if allocator_errors:
            print("\nValidation errors:", file=sys.stderr)
            for error in allocator_errors:
                print(f"  - {error}", file=sys.stderr)
            return False
        return True

    # --list-outputs: resolve the output layout from the deployment model and exit
    # without rendering. Keep stdout clean (path list only): diagnostics go to stderr.
    if args.list_outputs:
        try:
            deployment_yaml = args.deployment_yaml.resolve()
            _saved_stdout = sys.stdout
            sys.stdout = sys.stderr
            try:
                input_data = load_input_data(input_base, deployment_yaml)
            finally:
                sys.stdout = _saved_stdout
        except Exception as e:
            print(f"error: {e}", file=sys.stderr)
            return 1
        for service in getattr(input_data, "services", []):
            if not hasattr(service, "generation_mode") or not service.generation_mode:
                service["generation_mode"] = args.generation_mode
        for dataUnit in getattr(input_data, "dataUnits", []):
            if not hasattr(dataUnit, "generation_mode") or not dataUnit.generation_mode:
                dataUnit["generation_mode"] = args.generation_mode

        _saved_stdout = sys.stdout
        sys.stdout = sys.stderr
        try:
            if not _validate_input_data(input_data):
                return 1
        finally:
            sys.stdout = _saved_stdout

        for path in sorted(_resolve_output_paths(input_data)):
            print(path)
        return 0

    if args.output is None:
        print(
            "error: --output is required unless --list-outputs is given",
            file=sys.stderr,
        )
        return 1
    output_base = args.output.resolve()

    print(f"Input base directory: {input_base}")
    print(f"Output base directory: {output_base}")
    print()

    # Load deployment.yaml as the single source of truth
    try:
        deployment_yaml = args.deployment_yaml.resolve()
        input_data = load_input_data(input_base, deployment_yaml)
    except Exception as e:
        print(f"error: {e}", file=sys.stderr)
        return 1

    # Apply CLI generation-mode override to services that don't have explicit generation_mode set
    for service in getattr(input_data, "services", []):
        if not hasattr(service, "generation_mode") or not service.generation_mode:
            service["generation_mode"] = args.generation_mode
    for dataUnit in getattr(input_data, "dataUnits", []):
        if not hasattr(dataUnit, "generation_mode") or not dataUnit.generation_mode:
            dataUnit["generation_mode"] = args.generation_mode

    if not _validate_input_data(input_data):
        return 1
    _resolve_memory_allocators(input_data)

    enrich_model(input_data)

    # Generate all file types using the unified clusters.yaml data
    try:
        has_mock_mode_service = _has_mock_mode_service(input_data)

        if args.no_clean:
            print("Skipping cleanup of previously generated files (--no-clean).")
        else:
            clean_previous_generated_files(output_base)

        if has_mock_mode_service:
            print("Mock generation mode detected: generating interface files only.")
            generate_files("global", input_data, input_base, output_base)
        else:
            generate_files("global", input_data, input_base, output_base)
            generate_files(
                "per_cluster",
                input_data,
                input_base,
                output_base,
                items=input_data.clusters,
                item_key="cluster",
            )
        generate_files(
            "per_type_module",
            input_data,
            input_base,
            output_base,
            items=getattr(input_data, "typeModules", None) or [],
            item_key="typeModule",
        )
        generate_files(
            "per_service",
            input_data,
            input_base,
            output_base,
            items=input_data.services,
            item_key="service",
        )
        generate_files(
            "per_data_unit",
            input_data,
            input_base,
            output_base,
            items=getattr(input_data, "dataUnits", []),
            item_key="dataUnit",
        )

        # Format all generated C++ files with clang-format
        format_cpp_files(output_base, args.clang_format_config)

        print("\nAll file generation completed successfully!")
        return 0

    except Exception as e:
        print(f"\nError during generation: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
