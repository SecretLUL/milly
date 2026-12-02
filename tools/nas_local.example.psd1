# Copy this file to "tools\nas_local.psd1" (ignored by Git)
# and enter your own server/NAS credentials there.
@{
    Nas            = '192.168.1.10'
    TailscaleIp    = ''
    ShimIp         = ''
    Account        = 'my-user'
    StackDir       = '/opt/milly'
    DefaultServer  = 'play.milly.ammarnashar.dev'
    AccountApiUrl  = 'https://play.milly.ammarnashar.dev'
    CaddyDomain    = ''
    Port           = 27015
    ApiPort        = 8770
    WebPort        = 8771
}
