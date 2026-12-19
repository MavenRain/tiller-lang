def Odd : Type := quot (cell {one => 1}) by Cyclic 2
def bad : Odd -> Odd -> Odd := multiply Odd
