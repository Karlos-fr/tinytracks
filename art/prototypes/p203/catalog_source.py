#!/usr/bin/env python3
"""@file catalog_source.py
@brief Lit le contrat ferroviaire commun et contrôle les ports des maillages exportés.
"""
import importlib.util
import json
import math
from pathlib import Path


def validator():
    """Charge le module de validation partagé avec le build, sans le copier."""
    tool=Path(__file__).resolve().parents[3]/'tools/validate_rail_catalog.py'
    spec=importlib.util.spec_from_file_location('tinytracks_rail_validator',tool)
    module=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_catalog(path):
    """Charge le catalogue après validation par le même module que le build."""
    path=Path(path).resolve()
    module=validator()
    data=json.loads(path.read_text(encoding='utf-8'),object_pairs_hook=module.reject_duplicates)
    module.validate(data)
    return data


def verify_export_ports(piece, ports):
    """Compare les positions, altitudes et tangentes des axes exportés au contrat JSON.

    L'altitude d'un port (altitude_plates, en plaques) est mesurée par rapport au port d'entrée :
    la hauteur exportée doit en différer de altitude_plates × PLATE_HEIGHT.
    """
    expected=piece['ports']
    assert len(ports)==len(expected), f"{piece['id']}: nombre de ports incorrect"
    plate=validator().PLATE_HEIGHT
    for actual, ref in zip(ports,expected):
        position=actual['position']
        assert math.dist((position[0],position[2]),ref['point'])<1e-8, f"{piece['id']}: position de port"
        rise=position[1]-ports[0]['position'][1]
        assert abs(rise-ref.get('altitude_plates',0)*plate)<1e-12, f"{piece['id']}: altitude de port"
        angle=ref['heading']*math.pi/16
        tangent=actual['tangent']
        assert math.dist((tangent[0],tangent[2]),(math.sin(angle),-math.cos(angle)))<1e-8, f"{piece['id']}: tangente"
