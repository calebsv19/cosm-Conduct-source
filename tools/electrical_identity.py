"""Authored ESP v1 identity spelling, not an electrical model or generic JSON coercion.

resistor_authoring.compose makes exactly seven setup values binary64 and copies
six into its circuit plus the source-voltage event value. Other tokens, including
integer times, sensor addresses and switch levels, keep their declared types.
Canonical copies are used for producer hashes; raw export bytes are never changed.
"""
import copy

FLOAT_FIELDS = {
    'source_v': (0, 26), 'source_resistance_ohm': (0, 100),
    'source_shunt_ohm': (.001, 10), 'branch_shunt_ohm': (.001, 10),
    'load_resistance_ohm': (.01, 1e9), 'current_limit_a': (.000001, 100),
    'source_step_v': (0, 26),
}
TIME_FIELDS = ('source_step_start_ms', 'source_step_end_ms', 'switch_open_ms', 'switch_close_ms')


def canonical_authored(root, *, keys, number, integer, require, encoded):
    """Reconstruct only schema-defined authored binary64 fields on detached copies."""
    keys(root, 'schema prepared ledger')
    require(isinstance(root['ledger'],dict), 'authored ledger object required')
    out = dict(root); prepared = copy.deepcopy(root['prepared']); ledger = dict(root['ledger'])
    out.update(prepared=prepared, ledger=ledger)
    keys(prepared, 'schema setup builder_sha256 template_sha256 ledger_plan ledger_plan_id plan_id')
    require(prepared['schema'] == 'esp_resistor_prepared_v1', 'prepared schema')
    setup = prepared['setup']
    keys(setup, 'schema duration_us ' + ' '.join(FLOAT_FIELDS) + ' ' + ' '.join(TIME_FIELDS))
    require(setup['schema'] == 'esp_resistor_setup_v1', 'authored setup schema')
    for key, (low, high) in FLOAT_FIELDS.items():
        value = number(setup[key]); require(low <= value <= high, 'authored range: '+key)
        setup[key] = float(value)
        require(setup[key] == value, 'inexact integer-to-binary64 input')
    duration = integer(setup['duration_us'], 1, 300000000)
    events = []
    for start, end, kind, target, value in (
        ('source_step_start_ms','source_step_end_ms','source_voltage','source',setup['source_step_v']),
        ('switch_open_ms','switch_close_ms','level','branch_1',0),
    ):
        a = integer(setup[start],0,300000); b = integer(setup[end],0,300000)
        if a == b == 0: continue
        require(a < b and b*1000 <= duration, 'authored event horizon')
        events.append(dict(kind=kind,target=target,start_ms=a,end_ms=b,value=value))

    def plan(value):
        keys(value, 'model run_id timebase duration_us circuit scenario model_sources circuit_sha256')
        require(value['model']=='source_shunt_fixed_resistor_v1' and value['run_id']=='authored_resistor', 'authored plan profile')
        keys(value['timebase'], 'origin ticks_per_second')
        integer(value['timebase']['ticks_per_second'],1000000,1000000)
        require(value['timebase']['origin']=='run_start', 'authored time origin')
        require(integer(value['duration_us'],1,300000000)==duration, 'authored duration binding')
        circuit = value['circuit']
        keys(circuit, 'schema id provenance grounds rails branches sensors source_shunts converter_outputs environment_sensors measurement_cuts')
        require(circuit['schema']=='codework_dc_circuit_v2', 'authored circuit schema')
        for key in ('rails','branches','sensors','source_shunts','measurement_cuts'):
            require(isinstance(circuit[key],list) and len(circuit[key])==1, 'authored circuit shape: '+key)
        require(circuit['converter_outputs']==[] and circuit['environment_sensors']==[], 'authored circuit outputs')
        rail, branch, shunt, sensor, cut = [circuit[k][0] for k in ('rails','branches','source_shunts','sensors','measurement_cuts')]
        keys(rail, 'id ground source_v min_v max_v resistance_ohm current_limit_a')
        keys(branch, 'id rail ground shunt_ohm load'); keys(branch['load'], 'kind resistance_ohm')
        keys(shunt, 'id rail ground shunt_ohm')
        keys(sensor, 'id provider instance bus address vcc_v ground branch vin_plus vin_minus configuration current_lsb_ua sample_interval_ms offset_uv')
        keys(cut, 'id rail branches sensors')
        integer(rail['min_v'],0,0); integer(rail['max_v'],26,26)
        for key in ('address','configuration','current_lsb_ua','sample_interval_ms','offset_uv'):
            integer(sensor[key],-2147483648,2147483647)
        require(rail['id']=='source' and branch['id']=='branch_1' and branch['load']['kind']=='resistor', 'authored topology')
        # Explicit paths from compose(), never suffix-based or recursive number conversion.
        for container,key,source in (
            (rail,'source_v','source_v'),(rail,'resistance_ohm','source_resistance_ohm'),
            (rail,'current_limit_a','current_limit_a'),(shunt,'shunt_ohm','source_shunt_ohm'),
            (branch,'shunt_ohm','branch_shunt_ohm'),(branch['load'],'resistance_ohm','load_resistance_ohm'),
        ):
            original = number(container[key]); container[key] = float(original)
            require(original == container[key] and encoded(container[key])==encoded(setup[source]), 'authored setup/circuit binding: '+source)
        scenario = value['scenario']; keys(scenario, 'schema id controller events')
        require(scenario['schema']=='codework_dc_scenario_v1' and scenario['id']=='authored_resistor_windows' and scenario['controller'] is None, 'authored scenario')
        require(isinstance(scenario['events'],list) and len(scenario['events'])<=2, 'authored events')
        for event in scenario['events']:
            keys(event, 'kind target start_ms end_ms value')
            integer(event['start_ms'],0,300000); integer(event['end_ms'],1,300000)
            if event['kind']=='source_voltage':
                v=number(event['value']); event['value']=float(v); require(v==event['value'], 'inexact authored event')
            else: require(event['kind']=='level' and type(event['value']) is int and event['value']==0, 'authored switch integer')
        require(encoded(scenario['events'])==encoded(events), 'authored setup/event binding')
        return value

    prepared['ledger_plan'] = plan(prepared['ledger_plan'])
    ledger['plan'] = plan(copy.deepcopy(ledger['plan']))
    return out
