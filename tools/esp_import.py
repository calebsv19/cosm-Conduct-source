"""Thermal-owned review of an unchanged accepted ESP export. No solver policy."""
import copy
from fractions import Fraction
from pathlib import Path
import electrical_heat as heat


def grid(duration_us, draft):
    horizon = Fraction(duration_us, 1000000)
    current = Fraction(draft['step_num'], draft['step_den'])
    if current * draft['steps'] == horizon:
        return draft['steps'], current
    choices = [(n, horizon/n) for n in range(1, 1001)
               if (horizon/n).numerator <= 1000000 and (horizon/n).denominator <= 1000000]
    heat.require(choices, 'ESP horizon has no supported exact grid; no rounding permitted')
    return min(choices, key=lambda pair: (abs(pair[1]-current), pair[0]))


def describe(draft, prepared, raw, origin='saved scenario'):
    value = heat.ledger(raw)
    root = heat.decode(raw)
    return dict(candidate=copy.deepcopy(draft), receipt=prepared['receipt'],
                components=[dict(id=c['id'], kind=c['kind'], energy_j=c['known_dissipated_energy_j'])
                            for c in value['totals']['components'] if c['kind'] in heat.KINDS],
                duration_us=value['plan']['duration_us'], grid_changed=False,
                prepared_id=root.get('prepared', {}).get('plan_id'), template_origin=origin)


def review(path, template, native, validate, source_sha256=None, selected=None):
    path = Path(path).absolute()
    raw = heat.read(path)
    if source_sha256 is not None:
        heat.digest(source_sha256)
        heat.require(heat.sha(raw) == source_sha256, 'ESP raw source SHA256 mismatch')
    value = heat.ledger(raw)
    components = [dict(id=c['id'], kind=c['kind'], energy_j=c['known_dissipated_energy_j'])
                  for c in value['totals']['components'] if c['kind'] in heat.KINDS]
    heat.require(1 <= len(components) <= 3, 'unsupported ESP dissipative component profile')
    if selected is None: selected = [c['id'] for c in components]
    heat.require(isinstance(selected, list) and 1 <= len(selected) <= 3 and
                 all(isinstance(cid, str) for cid in selected) and len(set(selected)) == len(selected) and
                 set(selected) <= {c['id'] for c in components}, 'unsupported/duplicate/empty allocation')
    draft = copy.deepcopy(template)
    steps, dt = grid(value['plan']['duration_us'], draft)
    changed = (steps, dt.numerator, dt.denominator) != (draft['steps'], draft['step_num'], draft['step_den'])
    draft.update(steps=steps, step_num=dt.numerator, step_den=dt.denominator)
    if changed: draft['samples'] = sorted({0, steps, *(i*steps//8 for i in range(1,8))})
    draft['electrical'] = dict(source_path=str(path), source_sha256=heat.sha(raw), expected_plan_id=value['plan_id'],
                               allocations=[dict(component_id=cid, layer_id=draft['layer']['id']) for cid in selected])
    draft, prepared = validate(draft, native)
    # Re-read across admission. There is no save or solve during review.
    heat.require(heat.read(path) == raw, 'ESP source changed during import review')
    root = heat.decode(raw)
    return dict(candidate=draft, receipt=prepared['receipt'], components=components,
                duration_us=value['plan']['duration_us'], grid_changed=changed,
                prepared_id=root.get('prepared', {}).get('plan_id'),
                template_origin='current scenario' if template else 'illustrative example')


def dispatch(op, args, state, native, validate, example):
    if op == 'import_esp':
        heat.require(set(args) <= {'path','source_sha256'} and 'path' in args, 'import arguments')
        heat.require('import_review' not in state, 'finish or cancel existing import review')
        state['import_review'] = review(args['path'], state.get('draft') or example(0), native, validate, args.get('source_sha256'))
        state['import_review']['template_origin'] = 'current scenario' if state.get('draft') else 'illustrative example'
    elif op == 'import_select':
        heat.keys(args, 'component_ids')
        previous = state['import_review']; d = previous['candidate']
        state['import_review'] = review(d['electrical']['source_path'], d, native, validate,
                                       d['electrical']['source_sha256'], args['component_ids'])
        state['import_review']['grid_changed'] = previous['grid_changed']
        state['import_review']['template_origin'] = previous['template_origin']
    elif op == 'import_accept':
        heat.keys(args, '')
        previous = state['import_review']; d = previous['candidate']
        accepted = review(d['electrical']['source_path'], d, native, validate,
                          d['electrical']['source_sha256'], [a['component_id'] for a in d['electrical']['allocations']])
        accepted['grid_changed'] = previous['grid_changed']
        accepted['template_origin'] = previous['template_origin']
        state['previous_draft'] = state.get('draft')
        state['draft'] = accepted['candidate']; state['import_info'] = accepted
        state.pop('import_review')
    elif op == 'import_cancel':
        heat.keys(args, ''); heat.require('import_review' in state, 'no import review')
        state.pop('import_review')
    elif op == 'import_restore':
        heat.keys(args, ''); heat.require('import_review' not in state, 'cancel review before restoring prior scenario')
        heat.require('previous_draft' in state, 'no previous scenario')
        previous = state.pop('previous_draft')
        if previous is None: state.pop('draft', None)
        else: state['draft'] = previous
        state.pop('import_info', None)
    else: raise ValueError('unknown import operation')
    return state
