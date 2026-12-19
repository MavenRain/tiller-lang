def Unit : Type := quot (cell {only}) by Tags
def TooDeep : Type := quot (cocell {step : Unit}) by Depth 9
