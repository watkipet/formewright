<?xml version="1.0" encoding="UTF-8"?>
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
  xmlns:xs="http://www.w3.org/2001/XMLSchema" xmlns:svg="http://www.w3.org/2000/svg"
  exclude-result-prefixes="#all">
  <xsl:output method="xml"/>
  <xsl:mode on-no-match="shallow-copy"/>
  <xsl:param name="asset-uri" as="xs:string" required="yes"/>
  <xsl:param name="layout-uri" as="xs:string" required="yes"/>
  <xsl:param name="style-uri" as="xs:string" required="yes"/>
  <xsl:variable name="layout" select="doc($layout-uri)/layout"/>
  <xsl:variable name="style" select="doc($style-uri)/style"/>
  <xsl:key name="by-id" match="*[@id]" use="@id"/>

  <xsl:template match="/">
    <xsl:if test="not(Pandoc/meta/entry[@key='title'][normalize-space()]) or not(Pandoc/blocks/*)">
      <xsl:message terminate="yes">Publication requires a Pandoc title and at least one content block.</xsl:message>
    </xsl:if>
    <xsl:if test="not($style) or $style/* or count($style/@*) ne 5
      or not($style/@body-font = ('serif', 'sans-serif', 'monospace'))
      or not(matches($style/@text-color, '^#[0-9a-fA-F]{6}$'))
      or not(matches($style/@heading-color, '^#[0-9a-fA-F]{6}$'))
      or not(matches($style/@link-color, '^#[0-9a-fA-F]{6}$'))
      or not(matches($style/@body-size-pt, '^([8-9]|1[0-8])$'))">
      <xsl:message terminate="yes">Unsupported style. See the fixture style.xml for the supported fields.</xsl:message>
    </xsl:if>
    <xsl:if test="not($layout) or $layout/@*[not(name() = 'mode' and . = 'flow')] or count($layout/page) ne 1
      or $layout/*[not(self::page or self::figure)] or $layout/*/*
      or count($layout/page/@*) ne 3
      or (some $a in ($layout/page/@width-mm, $layout/page/@height-mm, $layout/page/@margin-mm)
          satisfies not($a castable as xs:decimal))
      or not($layout/page/@width-mm and $layout/page/@height-mm and $layout/page/@margin-mm)">
      <xsl:message terminate="yes">Layout requires one page with numeric width, height and margin in millimeters; only figure contracts are supported.</xsl:message>
    </xsl:if>
    <xsl:if test="$layout/page/@margin-mm &lt;= 0
      or $layout/page/@width-mm &lt;= (2 * $layout/page/@margin-mm)
      or $layout/page/@height-mm &lt;= (2 * $layout/page/@margin-mm)">
      <xsl:message terminate="yes">Page margins leave no feasible content area.</xsl:message>
    </xsl:if>
    <xsl:for-each-group select="Pandoc//*[@id]" group-by="@id">
      <xsl:if test="count(current-group()) ne 1">
        <xsl:message terminate="yes">Duplicate content ID <xsl:value-of select="current-grouping-key()"/>.</xsl:message>
      </xsl:if>
    </xsl:for-each-group>
    <xsl:for-each-group select="$layout/figure" group-by="string(@id)">
      <xsl:if test="count(current-group()) ne 1 or not(current-grouping-key())">
        <xsl:message terminate="yes">Missing or duplicate figure contract ID.</xsl:message>
      </xsl:if>
    </xsl:for-each-group>
    <xsl:variable name="source" select="."/>
    <xsl:for-each select="$layout/figure">
      <xsl:if test="not(key('by-id', @id, $source)[self::Figure or self::CodeBlock[contains-token(@class, 'mermaid')]])">
        <xsl:message terminate="yes">No figure matches contract <xsl:value-of select="@id"/>.</xsl:message>
      </xsl:if>
    </xsl:for-each>
    <xsl:apply-templates/>
  </xsl:template>

  <xsl:template match="Link[starts-with(@href, '#')]">
    <xsl:if test="not(key('by-id', substring(@href, 2)))">
      <xsl:message terminate="yes">Unresolved reference <xsl:value-of select="@href"/>.</xsl:message>
    </xsl:if>
    <xsl:next-match/>
  </xsl:template>

  <xsl:template name="asset">
    <xsl:param name="name" as="xs:string" required="yes"/>
    <xsl:param name="id" as="xs:string" required="yes"/>
    <xsl:if test="not(matches($name, '^assets/[a-zA-Z0-9_-][a-zA-Z0-9_.-]*\.svg$'))">
      <xsl:message terminate="yes">Unsupported SVG reference <xsl:value-of select="$name"/>.</xsl:message>
    </xsl:if>
    <xsl:variable name="uri" select="resolve-uri(substring-after($name, 'assets/'), $asset-uri)"/>
    <xsl:if test="not(doc-available($uri)) or not(doc($uri)/svg:svg)">
      <xsl:message terminate="yes">Missing or invalid SVG <xsl:value-of select="$name"/>.</xsl:message>
    </xsl:if>
    <xsl:attribute name="src" select="$name"/>
    <xsl:variable name="contract" select="$layout/figure[@id=$id]"/>
    <xsl:if test="$contract">
      <xsl:variable name="v" select="tokenize(normalize-space(doc($uri)/svg:svg/@viewBox), '[ ,]+')"/>
      <xsl:variable name="fields" select="('width-mm','min-width-mm','max-width-mm','min-height-mm','max-height-mm','min-ratio','max-ratio')"/>
      <xsl:if test="count($contract/@*) ne 8
        or (some $field in $fields satisfies not($contract/@*[local-name()=$field] castable as xs:decimal))
        or count($v) ne 4 or (some $n in $v satisfies not($n castable as xs:decimal))">
        <xsl:message terminate="yes">Figure contract <xsl:value-of select="$id"/> needs numeric dimensions, ratio bounds and an SVG viewBox.</xsl:message>
      </xsl:if>
      <xsl:variable name="w" select="xs:decimal($contract/@width-mm)"/>
      <xsl:variable name="vw" select="xs:decimal($v[3])"/>
      <xsl:variable name="vh" select="xs:decimal($v[4])"/>
      <xsl:if test="min(($w, $vw, $vh, $contract/@min-width-mm, $contract/@min-height-mm, $contract/@min-ratio) ! xs:decimal(.)) &lt;= 0">
        <xsl:message terminate="yes">Figure dimensions and lower bounds must be positive for <xsl:value-of select="$id"/>.</xsl:message>
      </xsl:if>
      <xsl:variable name="ratio" select="$vw div $vh"/>
      <xsl:variable name="h" select="$w div $ratio"/>
      <xsl:if test="$w &lt; $contract/@min-width-mm or $w &gt; $contract/@max-width-mm
          or $h &lt; $contract/@min-height-mm or $h &gt; $contract/@max-height-mm
          or $ratio &lt; $contract/@min-ratio or $ratio &gt; $contract/@max-ratio
          or $w &gt; ($layout/page/@width-mm - 2 * $layout/page/@margin-mm)
          or $h &gt; ($layout/page/@height-mm - 2 * $layout/page/@margin-mm)">
        <xsl:message terminate="yes">Unsatisfied figure geometry for <xsl:value-of select="$id"/>.</xsl:message>
      </xsl:if>
      <xsl:attribute name="width" select="$w || 'mm'"/>
    </xsl:if>
  </xsl:template>

  <xsl:template match="Image">
    <xsl:variable name="id" select="string((ancestor::Figure[@id][1]/@id, @id)[1])"/>
    <Image>
      <xsl:copy-of select="@* except (@src, @width[$layout/figure[@id=$id]], @height[$layout/figure[@id=$id]])"/>
      <xsl:call-template name="asset">
        <xsl:with-param name="id" select="$id"/>
        <xsl:with-param name="name" select="string(@src)"/>
      </xsl:call-template>
      <xsl:apply-templates/>
    </Image>
  </xsl:template>

  <xsl:template match="CodeBlock[contains-token(@class, 'mermaid')]">
    <xsl:if test="not(@id) or not(normalize-space(@caption)) or not(normalize-space())">
      <xsl:message terminate="yes">A Mermaid block requires an ID, caption and diagram source.</xsl:message>
    </xsl:if>
    <Figure id="{@id}">
      <Caption><Plain><xsl:value-of select="@caption"/></Plain></Caption>
      <Plain><Image>
        <xsl:call-template name="asset">
          <xsl:with-param name="id" select="string(@id)"/>
          <xsl:with-param name="name" select="'assets/' || @id || '.svg'"/>
        </xsl:call-template>
        <xsl:value-of select="@caption"/>
      </Image></Plain>
    </Figure>
  </xsl:template>
</xsl:stylesheet>
