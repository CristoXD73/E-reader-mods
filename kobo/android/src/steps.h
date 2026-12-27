/* steps.h : the real steps of the start, for the loading bar. Percent = when the step came in a measured start (1% is about 1 s in the simulator).
 * a9boot sees each step in Android's log and writes it to /dev/a9status; a9screen shows it. A step that never comes does no harm: the next one catches up. */
static const struct { int p; const char *tag,*m,*say; } STEPS[]={
    { 9,"Zygote","Preloading classes","Loading Android's building blocks"},
    {13,"Zygote","Preloading resources","Loading pictures and text"},
    {15,"SystemServer","Entered the Android","Android's heart is beating"},
    {18,"SystemServer","StartPackageManagerService","Looking through the apps"},
    {22,"SystemServer","StartWindowManagerService","Starting the windows"},
    {27,"ActivityManager","System now ready","Android is ready inside"},
    {29,"ActivityManager","START u0 {act=android.intent.action.MAIN cat=[android.intent.category.HOME]","Starting the home screen"},
    {37,"boot","completed","Android has started"},
    {42,"ActivityManager","Start proc *:com.audible.application/","Opening Audible"},
    {50,"FirebaseApp","","Audible: waking up"},
    {56,"com.audible.application/MAPInit","","Audible: your account"},
    {60,"WeblabManagerImpl","","Audible: its settings"},
    {62,"com.audible.application/LocalDataStorageV2","","Audible: its storage"},
    {66,"UserPrefStorageManagerImpl","","Audible: your settings"},
    {72,"com.audible.playersdk.platform.impl.identity.IdentityProviderImpl","","Audible: the player"},
    {83,"com.audible.widevinecdm.drm.MediaDrmFactoryImpl","","Audible: book protection"},
    {87,"com.audible.playersdk.stats.InternalStatsManagerImpl","","Audible: listening history"},
    {90,"com.audible.playersdk.player.AudibleAudioTrackBufferSizeProvider$Companion","","Audible: the sound"},
    {92,"com.audible.playersdk.stats.StatsLoggerImpl","","Audible: almost there"},
    {97,"ActivityManager","START u0 *cmp=com.audible.application/.MainNavigationActivity","Audible: drawing its first page"},
    {100,"","",""} };      /* Audible is really on the screen (a9screen sees that itself) */
