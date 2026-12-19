def forBody : I := i0
def usesBody : I -> I := fun (d : I) => meet d forBody
def lawBody : (d : I) -> Path I (usesBody d) i0 := fun (d : I) => refl
