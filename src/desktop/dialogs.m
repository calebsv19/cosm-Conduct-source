#import <Cocoa/Cocoa.h>
#include <string.h>
int thermal_choose_path(int saving,char *path,size_t capacity) {
    @autoreleasepool {
        NSString *selected=nil;
        if(saving==16||saving==11||saving==12||saving==1||saving==2||saving==4||saving==6||saving==8){NSSavePanel *panel=[NSSavePanel savePanel];panel.title=saving==16?@"Export NEW external report prefix folder":saving==11||saving==12?@"Choose NEW heated scenario, study or run path":saving>=4?@"Save new assembly scenario, checkpoint or result":saving==2?@"Export completed coupled observations":@"Save as new thermal experiment directory";panel.nameFieldStringValue=saving==16?@"receiver-report-prefix":saving==4?@"assembly-scenario.json":saving==6?@"assembly-result.json":saving==8?@"assembly-checkpoint":saving==2?@"thermal-coupled-result":@"thermal-experiment";if([panel runModal]==NSModalResponseOK)selected=panel.URL.path;}
        else {NSOpenPanel *panel=[NSOpenPanel openPanel];panel.title=saving==15?@"Open external receiver report folder (read-only)":saving==10?@"Open sealed heated-member experiment":saving>=4?@"Open assembly scenario, checkpoint or result":saving==3?@"Replay coupled observations (read-only)":@"Open thermal experiment directory";panel.canChooseDirectories=saving==15||saving==0||saving==3||saving==9||saving==10||saving==13;panel.canChooseFiles=!panel.canChooseDirectories;panel.allowsMultipleSelection=NO;if([panel runModal]==NSModalResponseOK)selected=panel.URL.path;}
        if(!selected)return 0;const char *value=selected.fileSystemRepresentation;if(strlen(value)>=capacity)return 0;strcpy(path,value);return 1;
    }
}

void thermal_activate(void) { [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular]; [NSApp activateIgnoringOtherApps:YES]; }
