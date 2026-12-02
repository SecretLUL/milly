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
    # Optional separate target for static landing page (tools\nas_web_deploy.ps1):
    # WebNas       = 'my-nas'
    # WebAccount   = 'my-user'
    # WebShimIp    = '192.168.1.222'
    # WebStackDir  = '/volume1/docker/milly'
}
