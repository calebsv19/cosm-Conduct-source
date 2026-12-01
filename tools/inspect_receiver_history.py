#!/usr/bin/env python3
"""Read-only receiver-history inspection; creates reports, never imports into a session."""
import argparse
import json
import sys
from pathlib import Path
from receiver_history import external, report


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    actions=parser.add_subparsers(dest='action',required=True)
    inspect=actions.add_parser('inspect')
    inspect.add_argument('--profile',choices=['warm-solid','shear256'],required=True)
    inspect.add_argument('--evidence',type=Path,required=True)
    inspect.add_argument('--manifest-sha256',required=True)
    inspect.add_argument('--identity-sha256',required=True)
    inspect.add_argument('--case',choices=['warm','off','reverse'],default='warm')
    inspect.add_argument('--patch',type=int,default=6)
    inspect.add_argument('--output',type=Path,required=True)
    examples=actions.add_parser('examples',help='List pinned read-only examples')
    examples.add_argument('--catalog',type=Path,required=True)
    example=actions.add_parser('example',help='Inspect a named pinned example into a new report folder')
    example.add_argument('name')
    example.add_argument('--catalog',type=Path,required=True)
    example.add_argument('--output',type=Path,required=True)
    replay=actions.add_parser('replay')
    replay.add_argument('directory',type=Path)
    replay.add_argument('--sha256',required=True,help='Expected frozen manifest SHA256 from the create receipt')
    args=parser.parse_args(argv)
    try:
        if args.action in ('example','examples'):
            from receiver_history.common import heat
            catalog=heat.decode(heat.read(args.catalog))
            heat.keys(catalog,'schema examples')
            heat.require(catalog['schema']=='thermal-history-inspection-examples-v1' and isinstance(catalog['examples'],dict), 'example catalog')
            if args.action=='examples':
                print(json.dumps({k:v['title'] for k,v in catalog['examples'].items()},indent=2))
                return 0
            item=catalog['examples'][args.name]
            heat.keys(item,'title profile case patch evidence manifest_sha256 identity_sha256')
            heat.require(item['profile'] in ('warm-solid','shear256'),'example profile')
            evidence=(args.catalog.absolute().parent/item['evidence']).absolute()
            if item['profile']=='warm-solid':view=external.warm(evidence,item['manifest_sha256'],item['identity_sha256'],item['case'])
            else:view=external.shear(evidence,item['manifest_sha256'],item['identity_sha256'],item['patch'])
            value=report.export(view,args.output)
        elif args.action=='replay':
            view=report.replay(args.directory,args.sha256)
            value=dict(status='frozen_external_inspection_valid',observations=len(view['observations']),
                       native_verified_result=False,final=view['observations'][-1])
        else:
            if args.profile=='warm-solid':
                view=external.warm(args.evidence,args.manifest_sha256,args.identity_sha256,args.case)
            else:
                view=external.shear(args.evidence,args.manifest_sha256,args.identity_sha256,args.patch)
            value=report.export(view,args.output)
        print(json.dumps(value,indent=2,allow_nan=False))
        return 0
    except (ValueError,KeyError,TypeError,OSError,OverflowError,RecursionError,UnicodeError,EOFError) as exc:
        print(f'receiver history refused: {exc}',file=sys.stderr)
        return 2


if __name__=='__main__':
    sys.exit(main())
