using System.Text;
using Dluma.QuestGraph.Core;
using Xunit;

namespace Dluma.QuestGraph.Core.Tests;

public sealed class QuestCatalogSemanticsTests
{
    [Theory]
    [InlineData("call-mod", true)]
    [InlineData("call-lua", true)]
    [InlineData("call-native", true)]
    [InlineData("show-effect", false)]
    public void AuthoringMetadataKeepsNamedTemplatesAndInspectorBindings(string command, bool builtin)
    {
        var signature = $",{command} <<phase_name>> " +
            (builtin ? "-mod=mod.id -handler=handler " : string.Empty) +
            "-arguments={} -wait=0";
        var parameters = builtin ? "name mod handler arguments wait" : "name arguments wait";
        var edf = $"# DLUMA authoring: {signature}\n,{command} {parameters} =\n" +
            "  Phase -type=<<wait guard>> -name=<(,name)> -time=<(,wait)>\n";
        var catalog = Extract(("quest_extensions.edf", QuestCatalogFormat.Edf, edf));
        var entry = Entry(catalog, command, QuestCatalogEntryKind.Macro);
        Assert.True(entry.IsInsertable);
        Assert.Equal(signature, entry.BuildMinimumTemplate());
        Assert.Equal(QuestInspectorFieldRole.PhaseName, entry.InspectorFields[0].Role);
        var arguments = Assert.Single(entry.InspectorFields, value => value.ParameterName == "arguments");
        Assert.Equal("arguments", arguments.NamedArgument);
        Assert.Null(arguments.Position);
        Assert.False(arguments.RequiresAngleBrackets);
        var wait = Assert.Single(entry.InspectorFields, value => value.ParameterName == "wait");
        Assert.Equal(QuestParameterEditorKind.Number, wait.EditorKind);

        var source = new QuestSourceSnapshot("metadata-contract", "quests/example.pxsl", 1,
            Encoding.UTF8.GetBytes(signature + "\n"));
        var document = PxslParser.Parse(source, catalog);
        var node = Assert.Single(document.SemanticNodes);
        Assert.False(node.IsOpaque);
        Assert.Empty(QuestInspectorService.Inspect(document, node.Id).UnknownArguments);
        var mutation = QuestInspectorMutationService.SetFieldValue(document, node.Id,
            arguments.Id, "{\"message\":\"hello world\"}");
        var result = QuestSourceEditService.Apply(source, mutation.Edits).Source;
        Assert.Contains("-arguments={\"message\":\"hello world\"}",
            Encoding.UTF8.GetString(result.Bytes.Span));
    }

    [Fact]
    public void NestedJsonWithEscapesAndAnglesRemainsOneArgument()
    {
        const string signature = ",call-mod <<phase_name>> -mod=mod.id -handler=handler -arguments={} -wait=0";
        var catalog = Extract(("extensions.edf", QuestCatalogFormat.Edf,
            $"# DLUMA authoring: {signature}\n,call-mod name mod handler arguments wait =\n  Phase -type=<<wait guard>> -name=<(,name)> -time=<(,wait)>\n"));
        const string json = "{\"nested\": {\"message\": \"hello \\\"world\\\" >>\"}, \"items\": [1, 2]}";
        var text = signature.Replace("{}", json) + "\n";
        var source = new QuestSourceSnapshot("json", "quests/example.pxsl", 1, Encoding.UTF8.GetBytes(text));
        var document = PxslParser.Parse(source, catalog);
        var node = Assert.Single(document.SemanticNodes);
        Assert.Empty(QuestInspectorService.Inspect(document, node.Id).UnknownArguments);
        var mutation = QuestInspectorMutationService.SetFieldValue(document, node.Id, "parameter:arguments", json);
        Assert.Equal(text, Encoding.UTF8.GetString(QuestSourceEditService.Apply(source, mutation.Edits).Source.Bytes.Span));
    }

    [Fact]
    public void MissingRequiredNamedFieldIsInsertedInAuthoringOrder()
    {
        const string signature = ",custom-action <<phase_name>> -mod=<<mod.id>> -handler=<<handler>> -arguments=<<{}>> -wait=0";
        var catalog = Extract(("extensions.edf", QuestCatalogFormat.Edf,
            $"# DLUMA authoring: {signature}\n,custom-action name mod handler arguments wait =\n  Phase -type=<<wait guard>>\n"));
        var text = signature.Replace("-handler=<<handler>> ", string.Empty) + "\n";
        var source = new QuestSourceSnapshot("metadata-insertion", "quests/example.pxsl", 1,
            Encoding.UTF8.GetBytes(text));
        var document = PxslParser.Parse(source, catalog);
        var node = Assert.Single(document.SemanticNodes);
        var mutation = QuestInspectorMutationService.SetFieldValue(document, node.Id,
            "parameter:handler", "start");
        var result = QuestSourceEditService.Apply(source, mutation.Edits).Source;
        Assert.Equal(signature.Replace("<<handler>>", "<<start>>") + "\n",
            Encoding.UTF8.GetString(result.Bytes.Span));
    }

    [Fact]
    public void StockShapedInputsProduceInsertableMacrosWithResolvedSemantics()
    {
        const string edf = """
            ### Forbidden ###
            ,qo class object =
              QuestObject -class=<(,class)> -name=<(,object)>

            ### SubPhase ###
            ,o class object =
              Object
                ,qo <(,class)> <(,object)>

            ### SimplePhase ###
            ,enable-multi name state =
              phase enable <(,name)> -state=<(,state)>
                ,BODY

            ,disable name =
              ,enable-multi <(,name)> -state=disabled
                ,o SyntheticClass SyntheticObject
                ,BODY

            ,semaphore name =
              Phase -type=semaphore -name=<(,name)>

            ,interactive-movie name =
              Phase -type=<<interactive movie>> -name=<(,name)>
                Scenario
                  ,o Scenario SyntheticScenario
                ,BODY

            ### Compound ###
            ,BLOCK name =
              Phase -type=AND -name=<(,name)>
                path
                  ,BODY
            """;
        const string config = """
            AutoExpand()
                Block(",interactive-movie")
                    Expand("pre")
                    Expand("post")
                Block(",BLOCK")
                    Expand("path")
            Descriptions()
                Desc(",enable-multi", ",enable-multi [phase_name]", "    ,o [objects_class] [object_name]", "")
                Desc(",interactive-movie", ",interactive-movie [phase_name]", "", "")
                Desc(",BLOCK", ",BLOCK [phase_name]", "", "")
                Desc("quest", "quest [quest_name] -final=[true|false]", "", "")
            """;
        const string phases = """
            <PhaseTypeDefinitions>
              <PhaseType name="AND"><path name="Path" quantity="+"/></PhaseType>
              <PhaseType name="interactive movie">
                <path name="PreMovie" quantity="?"/>
                <path name="PostMovie" quantity="?"/>
              </PhaseType>
              <PhaseType name="enable"><QuestObject name="Object" quantity="+"/></PhaseType>
              <PhaseType name="semaphore"/>
            </PhaseTypeDefinitions>
            """;
        const string objects = """
            <QuestObjectDefinitions>
              <QuestObject name="Object"><class name="SyntheticClass"/></QuestObject>
            </QuestObjectDefinitions>
            """;
        const string colors = """
            <ColorDefs>
              <PhaseType name="AND" color="102030" font-color="FFFFFF" short="block"/>
              <PhaseType name="interactive movie" color="0.1 0.2 0.3 0.5" short="imovie"/>
              <PhaseType name="enable" color="AABBCC"/>
              <PhaseType name="semaphore" color="112233"/>
            </ColorDefs>
            """;

        var catalog = Extract(
            ("quest-macros.edf", QuestCatalogFormat.Edf, edf),
            ("QuestEditorConfig.scr", QuestCatalogFormat.QuestEditorConfig, config),
            ("phases.xml", QuestCatalogFormat.PhaseDefinitionsXml, phases),
            ("objects.xml", QuestCatalogFormat.QuestObjectDefinitionsXml, objects),
            ("colors.xml", QuestCatalogFormat.QuestColorsXml, colors));

        var block = Entry(catalog, "BLOCK", QuestCatalogEntryKind.Macro);
        Assert.True(block.IsInsertable);
        Assert.True(block.IsCompileEligible);
        Assert.Equal(QuestCatalogFunctionalCategory.FlowAndContainers, block.Category);
        Assert.Equal("AND", block.ResolvedPhaseType);
        Assert.Equal("#102030", block.Style!.HeaderColor);
        Assert.Equal("#FFFFFF", block.Style.FontColor);
        Assert.Equal("block", block.Style.ShortName);
        var path = Assert.Single(block.ChildSlots,
            slot => slot.Kind == QuestCatalogChildSlotKind.Branch);
        Assert.Equal("branch:path", path.PortId);
        // ,BLOCK declares ,BODY under its path, and PXSL lets that path stay implicit,
        // so the container also owns an ordered body of nested macros.
        var body = Assert.Single(block.ChildSlots,
            slot => slot.Kind == QuestCatalogChildSlotKind.OrderedBody);
        Assert.Equal("body", body.PortId);

        var movie = Entry(catalog, "interactive-movie", QuestCatalogEntryKind.Macro);
        Assert.Equal(QuestCatalogFunctionalCategory.DialogueAndCinematics, movie.Category);
        Assert.Equal("interactive movie", movie.ResolvedPhaseType);
        Assert.Equal(new[] { "post", "pre" }, movie.PathSlotNames.Order().ToArray());
        Assert.Equal("#801A334C", movie.Style!.HeaderColor);

        var semaphore = Entry(catalog, "semaphore", QuestCatalogEntryKind.Macro);
        Assert.Equal(QuestCatalogFunctionalCategory.FlowAndContainers, semaphore.Category);

        var enable = Entry(catalog, "enable-multi", QuestCatalogEntryKind.Macro);
        Assert.Equal(QuestCatalogFunctionalCategory.WorldAndObjects, enable.Category);
        var objectSlot = Assert.Single(enable.ChildSlots);
        Assert.Equal("o", objectSlot.Id);
        Assert.Equal("+", objectSlot.Quantity);
        Assert.Equal(",o [objects_class] [object_name]", objectSlot.Template);
        Assert.Equal(",enable-multi _\n    ,o _ _",
            enable.BuildMinimumTemplate());

        var objectReference = Entry(catalog, "o", QuestCatalogEntryKind.Macro);
        Assert.Equal(QuestCatalogFunctionalCategory.ChildRecords, objectReference.Category);
        Assert.True(objectReference.IsInsertable);
        Assert.False(Entry(catalog, "qo", QuestCatalogEntryKind.Macro).IsInsertable);

        var disable = Entry(catalog, "disable", QuestCatalogEntryKind.Macro);
        Assert.Equal("enable-multi", disable.AliasTarget);
        Assert.Equal("enable", disable.ResolvedPhaseType);
        Assert.Contains("disable", enable.Aliases);

        Assert.True(Entry(catalog, "quest", QuestCatalogEntryKind.Macro).IsInsertable);
        Assert.All(catalog.Entries.Where(entry => entry.Kind is
            QuestCatalogEntryKind.Phase or QuestCatalogEntryKind.QuestObject or QuestCatalogEntryKind.Branch),
            entry => Assert.False(entry.IsInsertable));
        Assert.DoesNotContain(catalog.Entries, entry => entry.Name == "BODY");
        Assert.Equal(catalog.InsertableEntries.Count,
            catalog.InsertableEntries.Select(entry => entry.Name).Distinct(StringComparer.OrdinalIgnoreCase).Count());
    }

    [Fact]
    public void FirstDefinitionWinsSoProjectInputsOverrideInstalledInputs()
    {
        const string project = """
            ### SimplePhase ###
            ,shared project_value =
              Phase -type=<<project phase>> -name=<(,project_value)>
            """;
        const string installed = """
            ### SimplePhase ###
            ,shared installed_value =
              Phase -type=<<installed phase>> -name=<(,installed_value)>
            """;

        var catalog = Extract(
            ("project-private.edf", QuestCatalogFormat.Edf, project),
            ("installed-public.edf", QuestCatalogFormat.Edf, installed));
        var shared = Entry(catalog, "shared", QuestCatalogEntryKind.Macro);

        Assert.Equal("project phase", shared.ResolvedPhaseType);
        Assert.Equal(new[] { "project_value" }, shared.ParameterNames);
        Assert.Contains("project-private.edf", shared.Sources);
        Assert.DoesNotContain("installed-public.edf", shared.Sources);
    }

    private static QuestCatalog Extract(
        params (string Name, QuestCatalogFormat Format, string Text)[] definitions)
    {
        var streams = definitions
            .Select(definition => new MemoryStream(
                Encoding.UTF8.GetBytes(definition.Text),
                writable: false))
            .ToArray();
        try
        {
            return QuestCatalogExtractor.Extract(definitions.Select((definition, index) =>
                new QuestCatalogInput(definition.Name, definition.Format, streams[index])));
        }
        finally
        {
            foreach (var stream in streams)
                stream.Dispose();
        }
    }

    private static QuestCatalogEntry Entry(
        QuestCatalog catalog,
        string name,
        QuestCatalogEntryKind kind) => Assert.Single(catalog.Entries,
        entry => entry.Kind == kind && entry.Name.Equals(name, StringComparison.OrdinalIgnoreCase));
}
