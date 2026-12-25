"""Verify checkpoint selection without changing the local training library."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import center

with TemporaryDirectory() as tmp, patch.object(center, "HOME", Path(tmp)):
    folder = Path(tmp)
    (folder/"epoch-1.txt").write_text("checkpoint")
    d = dict(id="test", epochs=[], tests={}, reason="limit")
    center.record(d,"prior 0.72 0.9")
    center.record(d,"epoch 1 500 0.24 0.75 0.85 0.7 0.8 1")
    center.record(d,"epoch 2 500 0.22 0.73 0.85 0.7 0.76 1")
    try:
        center.promote(d,folder)
        raise AssertionError("incomplete test promoted")
    except ValueError:
        pass
    for group in ["capture30","stress15","desk","silent"]:
        for name in ["Finger","V1","V2","Previous"]:
            center.record(d,f"metric {group} {name} 2 0 0 1 0 0")
    center.record(d,"finished 1")
    center.promote(d,folder)
    first=center.best()
    assert first["score"]==0.75 and first["top"]==1
    for reason,prior in [("stopped",0.65),("early",0.8),("limit",0.75)]:
        d.update(id="later",reason=reason,prior=prior)
        center.promote(d,folder)
        assert not d["promoted"] and center.best()==first
    assert not center.start(0,12) and not center.start(1,1000)
    print("PASS: selection, incomplete, stopped, regression, tie and bounds")
