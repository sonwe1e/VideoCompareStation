@{
    # Passed to CTest -R. The build wrapper and quality checks read the same patterns.
    Groups = @{
        Core = '^(domain|application|presentation)[.]'
        Media = '^(media|platform)[.]'
        Images = '^(media[.]StillImageDecoderTests[.]|ui[.](Image|MainQmlContractTests[.](Image|FolderSidebar)))'
        Playback = '^(application[.]|media[.](SoftwareDecoderTests|SourceDecodeActorTests|MultiSourceFrameProviderTests)[.]|ui[.](Jog|ReviewControllerTests[.]|PreviewThumbnailControllerTests[.]|player_osc$|timeline_tracks$|timeline_thumbnail_cache$|ReviewActions$|MainQmlContractTests[.](Transport|Startup|.*(Scrub|Jog|Range|Playback))))'
        Sidebar = '^ui[.](VideoFolderModelTests[.]|video_file_sidebar[.]|ReviewControllerTests[.].*(History|Recent|Folder|Browser)|MainQmlContractTests[.].*(Sidebar|Recent|History|VideoFolder|NonBrowser|AutoBrowse))'
        Ui = '^ui[.]'
        Build = '^(quality|package)[.]'
        Shell = '^(shell_windows|app)[.]'
        Persistence = '^persistence_json[.]'
        Hardware = '^(hardware|performance|metrics-performance)[.]'
    }
    RepresentativeExclusion = '^ui[.].*([.]Windows([.]|$)|[.]scale-(1_25|1_5|2)$)'
}
